#include "Room.hpp"
#include "chess/Pgn.hpp"
#include "chess/Rules.hpp"

#include <QCryptographicHash>
#include <algorithm>
#include <openssl/crypto.h>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
constexpr qint64 minute = 60000;
constexpr qint64 day = 1440 * minute;
constexpr int limit = 8192;

QString hash(const QByteArray& data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}
QString seal(const QString& room, const QString& role, const QString& secret)
{
    return hash(room.toLatin1() + ':' + role.toLatin1() + ':' + secret.toLatin1());
}
bool proves(const Message& data, const QString& room, const QString& role, const QString& secret)
{
    const auto actual = seal(room, role, secret).toLatin1();
    const auto expected = data.value(role).toString().toLatin1();
    return actual.size() == expected.size()
        && CRYPTO_memcmp(actual.constData(), expected.constData(), static_cast<size_t>(actual.size())) == 0;
}
Message error(const Message& command, const QString& code)
{
    auto r = reply(u"error"_s, command);
    r.insert(u"code"_s, code);
    return r;
}
Message lobby(const Message& settings, const QString& room, bool rematch)
{
    const auto initial = settings.value(u"initialMs");
    const auto white = settings.value(u"white").toString();
    return {{u"v"_s, 1}, {u"type"_s, u"state"_s}, {u"room"_s, room}, {u"game"_s, randomHex()},
        {u"white"_s, rematch ? otherSeat(white) : white}, {u"initialMs"_s, initial},
        {u"incrementMs"_s, settings.value(u"incrementMs")}, {u"whiteMs"_s, initial}, {u"blackMs"_s, initial},
        {u"rev"_s, 0}, {u"phase"_s, u"waiting"_s}, {u"reason"_s, u"none"_s}, {u"result"_s, u"*"_s},
        {u"parent"_s, rematch ? settings.value(u"game").toString() : QString()},
        {u"assignment"_s, rematch ? randomHex() : QString()}, {u"moves"_s, QJsonArray{}},
        {u"offers"_s, QJsonArray{}}, {u"ready"_s, QJsonArray{}}, {u"votes"_s, QJsonArray{}}};
}
void end(Message& m, const QString& reason, chess::Outcome outcome)
{
    m.insert(u"phase"_s, u"final"_s);
    m.insert(u"reason"_s, reason);
    m.insert(u"result"_s, QString::fromStdString(chess::pgn::resultToken(outcome)));
}
void closeLobby(Message& m)
{
    m.insert(u"phase"_s, u"closed"_s);
    m.insert(u"reason"_s, u"cancelled"_s);
    m.insert(u"ready"_s, QJsonArray{});
}
void withdraw(Message& m, const QString& actor)
{
    auto ready = m.value(u"ready").toArray();
    for (qsizetype i = 0; i < ready.size(); ++i)
        if (ready.at(i) == actor)
            ready.removeAt(i);
    m.insert(u"ready"_s, ready);
}
} // namespace

Room::Room(Storage& db, Clock clock)
    : db_(db)
    , clock_(std::move(clock))
{
}

QString Room::seat(Connection socket) const
{
    if (!socket)
        return {};
    if (socket == creator_)
        return u"creator"_s;
    if (socket == guest_)
        return u"guest"_s;
    return {};
}

bool Room::recover(const Message& record)
{
    if (!state_.isEmpty() || record.value(u"format").toInt() != 1)
        return false;
    const auto saved = record.value(u"state").toObject();
    if (!validateState(saved, game_) || record.value(u"changed").toInteger(-1) < 0
        || record.value(u"created").toInteger(-1) < 0 || record.value(u"started").toInteger(-1) < 0)
        return false;
    state_ = saved;
    metadata_ = record;
    metadata_.remove(u"state"_s);
    tick(true);
    return db_.healthy();
}

bool Room::commit(Message next, Message metadata, const Message& receipt)
{
    next.insert(u"serial"_s, state_.value(u"serial").toInteger() + 1);
    if (next.value(u"phase") == u"closed"_s) {
        for (const auto& key : {u"creator"_s, u"guest"_s, u"invite"_s})
            metadata.remove(key);
    }
    if (!receipt.isEmpty())
        metadata.insert(u"decisions"_s, metadata.value(u"decisions").toInt() + 1);
    Message disk = metadata;
    disk.insert(u"state"_s, next);
    if (!db_.save(disk, receipt))
        return false;
    state_ = std::move(next);
    metadata_ = std::move(metadata);
    return true;
}

Message Room::bind(Connection socket, const Message& command)
{
    const auto reject = error(command, u"unavailable"_s);
    if (!seat(socket).isEmpty() || expired())
        return reject;
    const auto op = command.value(u"type").toString();
    auto next = state_;
    auto data = metadata_;
    QString actor;
    const auto now = clock_();
    if (op == u"create" && next.isEmpty()) {
        const auto room = randomHex();
        actor = u"creator"_s;
        next = lobby(command, room, false);
        data = {{u"format"_s, 1}, {u"created"_s, now}, {u"started"_s, now}, {u"changed"_s, now},
            {u"matches"_s, 1}, {u"ops"_s, 0}, {u"decisions"_s, 0},
            {u"invite"_s, seal(room, u"invite"_s, command.value(u"invite").toString())}};
    } else {
        const auto room = state_.value(u"room").toString();
        if (room.isEmpty() || room != command.value(u"room").toString())
            return reject;
        if (op == u"claim" && next.value(u"phase") == u"waiting"_s
            && next.value(u"assignment").toString().isEmpty()
            && proves(data, room, u"invite"_s, command.value(u"invite").toString())) {
            actor = u"guest"_s;
            data.remove(u"invite"_s);
            next.insert(u"assignment"_s, randomHex());
        } else if (op == u"resume") {
            const auto secret = command.value(u"secret").toString();
            const bool host = proves(data, room, u"creator"_s, secret);
            const bool guest = proves(data, room, u"guest"_s, secret);
            if (host == guest)
                return reject;
            actor = host ? u"creator"_s : u"guest"_s;
            withdraw(next, actor);
        } else
            return reject;
    }
    const auto room = next.value(u"room").toString();
    const auto nextSecret = command.value(u"nextSecret").toString();
    for (const auto& role : {u"invite"_s, u"creator"_s, u"guest"_s})
        if (proves(data, room, role, nextSecret))
            return reject;
    data.insert(actor, seal(room, actor, nextSecret));
    if (next.value(u"phase") == u"waiting"_s && clock_() - data.value(u"started").toInteger() >= 10 * minute)
        return reject;
    if (!commit(next, data))
        return error(command, u"busy"_s);
    (actor == u"creator" ? creator_ : guest_) = socket;
    auto response = reply(u"bound"_s, command);
    response.insert(u"room"_s, room);
    response.insert(u"seat"_s, actor);
    return response;
}

Message Room::execute(Connection socket, const Message& command)
{
    // Revalidate even local host requests before binding or dispatch.
    if (!socket || !db_.healthy() || !decode(encode(command), Direction::ToServer))
        return error(command, u"unavailable"_s);
    tick();
    const auto op = command.value(u"type").toString();
    if (op == u"create" || op == u"claim" || op == u"resume")
        return bind(socket, command);
    const auto actor = seat(socket);
    if (actor.isEmpty() || expired() || command.value(u"room") != state_.value(u"room"))
        return error(command, u"unavailable"_s);
    if (command.value(u"game") != state_.value(u"game"))
        return error(command, u"conflict"_s);
    if (op == u"sync")
        return state_;
    return mutate(actor, command);
}

Message Room::mutate(const QString& actor, const Message& command)
{
    const auto key = command.value(u"game").toString() + actor + command.value(u"id").toString();
    const auto fingerprint = hash(encode(command));
    const auto prior = db_.lookup(key);
    const auto conflict = error(command, u"conflict"_s);
    const auto illegal = error(command, u"illegal"_s);
    if (!db_.healthy())
        return error(command, u"busy"_s);
    if (!prior.isEmpty()) {
        if (prior.value(u"hash") != fingerprint)
            return conflict;
        return prior.value(u"receipt").toObject();
    }
    const int rev = state_.value(u"rev").toInt();
    if (command.contains(u"base") && command.value(u"base").toInt() != rev)
        return conflict;
    const auto phase = state_.value(u"phase").toString();
    const auto op = command.value(u"type").toString();
    auto next = state_;
    auto data = metadata_;
    auto board = game_;
    data.insert(u"ops"_s, data.value(u"ops").toInt() + 1);
    if (phase == u"waiting") {
        if (op == u"cancel")
            closeLobby(next);
        else if (op == u"ready") {
            auto ready = state_.value(u"ready").toArray();
            if (command.value(u"assignment") != state_.value(u"assignment") || ready.contains(actor))
                return illegal;
            ready.append(actor);
            if (ready.size() == 2) {
                if (!creator_ || !guest_)
                    return illegal;
                next.insert(u"phase"_s, u"live"_s);
                ready = QJsonArray{};
            }
            next.insert(u"ready"_s, ready);
        } else
            return illegal;
    } else if (phase == u"final" && op == u"rematch" && state_.value(u"reason") != u"aborted"_s
        && data.value(u"matches").toInt() <= 32) {
        auto votes = state_.value(u"votes").toArray();
        if (votes.contains(actor))
            return illegal;
        votes.append(actor);
        next.insert(u"votes"_s, votes);
        if (votes.size() == 2) {
            next = lobby(state_, state_.value(u"room").toString(), true);
            board.reset();
            data.insert(u"matches"_s, data.value(u"matches").toInt() + 1);
            data.insert(u"ops"_s, 0);
        }
    } else if (phase == u"live" && actor == mover(state_)) {
        const auto side = game_.sideToMove();
        auto offers = state_.value(u"offers").toArray();
        if (op == u"move") {
            if (board.isOver() || board.canRedo()
                || !board.playUci(command.value(u"uci").toString().toStdString()))
                return illegal;
            auto moves = state_.value(u"moves").toArray();
            moves.append(command.value(u"uci"));
            next.insert(u"moves"_s, moves);
            if (board.isOver())
                end(next, board.terminalReason() == chess::TerminalReason::Checkmate ? u"mate"_s : u"draw"_s,
                    board.outcome());
            else if (command.value(u"offer").toBool()) {
                offers.append(rev + 1);
                next.insert(u"offers"_s, offers);
            }
        } else if (op == u"accept" && !offers.isEmpty() && offers.last().toInt() == rev)
            end(next, u"accepted"_s, chess::Outcome::Draw);
        else if (op == u"resign")
            end(next, u"resign"_s, chess::outcomeFor(chess::TerminalReason::Resignation, side));
        else
            return illegal;
        next.insert(u"rev"_s, rev + 1);
    } else
        return illegal;

    const auto now = clock_();
    if ((phase == u"waiting" && now - data.value(u"started").toInteger() >= 10 * minute)
        || (phase == u"live" && remaining(now) == 0) || now - data.value(u"created").toInteger() >= 7 * day) {
        tick();
        return error(command, u"closed"_s);
    }
    if (phase == u"live" && state_.value(u"initialMs").toInteger() > 0) {
        const auto increment = op == u"move" ? state_.value(u"incrementMs").toInteger() : 0;
        next.insert(timeField(game_.sideToMove()), remaining(now) + increment);
    }
    if (next.value(u"game") != state_.value(u"game"))
        data.insert(u"started"_s, now);
    if (phase != u"final" || next.value(u"game") != state_.value(u"game"))
        data.insert(u"changed"_s, now);
    if (next.value(u"phase") == u"live"_s
        && (next.value(u"moves").toArray().size() >= kMaxPlies || data.value(u"ops").toInt() >= limit)) {
        next.insert(u"rev"_s, next.value(u"rev").toInt() + 1);
        end(next, u"aborted"_s, chess::Outcome::Ongoing);
    }
    if (next.value(u"phase") == u"waiting"_s && data.value(u"ops").toInt() >= limit)
        closeLobby(next);
    auto receipt = reply(u"receipt"_s, command);
    receipt.insert(u"room"_s, state_.value(u"room"));
    receipt.insert(u"game"_s, state_.value(u"game"));
    receipt.insert(u"serial"_s, state_.value(u"serial").toInteger() + 1);
    receipt.insert(
        u"rev"_s, next.value(u"game") == state_.value(u"game") ? next.value(u"rev") : state_.value(u"rev"));
    if (!commit(next, data, {{u"key"_s, key}, {u"hash"_s, fingerprint}, {u"receipt"_s, receipt}}))
        return error(command, u"busy"_s);
    game_ = std::move(board);
    return receipt;
}

void Room::detach(Connection socket)
{
    const auto actor = seat(socket);
    if (actor.isEmpty())
        return;
    (actor == u"creator" ? creator_ : guest_) = 0;
    if (state_.value(u"ready").toArray().contains(actor)) {
        auto next = state_;
        withdraw(next, actor);
        commit(next, metadata_);
    }
}

qint64 Room::remaining(qint64 now) const
{
    if (!state_.value(u"initialMs").toInteger())
        return -1;
    const auto ms = state_.value(timeField(game_.sideToMove())).toInteger();
    return std::max<qint64>(0, ms - std::max<qint64>(0, now - metadata_.value(u"changed").toInteger()));
}

void Room::tick(bool clockLost)
{
    if (state_.isEmpty() || !db_.healthy())
        return;
    auto next = state_;
    auto data = metadata_;
    const auto now = clock_();
    const bool absolute = now - data.value(u"created").toInteger() >= 7 * day;
    const auto phase = state_.value(u"phase").toString();
    if (phase == u"waiting"
        && (clockLost || absolute || now - data.value(u"started").toInteger() >= 10 * minute))
        closeLobby(next);
    else if (phase == u"live") {
        if (clockLost || absolute || (remaining(now) < 0 && now - data.value(u"changed").toInteger() >= day))
            end(next, u"aborted"_s, chess::Outcome::Ongoing);
        else if (remaining(now) == 0) {
            const auto side = game_.sideToMove();
            next.insert(timeField(side), 0);
            end(next, u"flag"_s, chess::outcomeFor(chess::timeoutReason(game_.position()), side));
        } else
            return;
        next.insert(u"rev"_s, next.value(u"rev").toInt() + 1);
    } else
        return;
    data.insert(u"changed"_s, now);
    commit(next, data);
}

bool Room::expired() const
{
    const auto phase = state_.value(u"phase").toString();
    return phase == u"closed"
        || (phase == u"final" && clock_() - metadata_.value(u"changed").toInteger() >= 10 * minute);
}

Message Room::sample() const
{
    if (state_.value(u"phase") != u"live"_s || !state_.value(u"initialMs").toInt())
        return {};
    return {{u"v"_s, 1}, {u"type"_s, u"clock"_s}, {u"room"_s, state_.value(u"room")},
        {u"game"_s, state_.value(u"game")}, {u"rev"_s, state_.value(u"rev")},
        {u"leftMs"_s, remaining(clock_())}};
}
} // namespace cines::net

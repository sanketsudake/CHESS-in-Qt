#include "Wire.hpp"
#include "chess/Pgn.hpp"
#include "chess/Rules.hpp"
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <openssl/rand.h>
#include <stdexcept>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
constexpr qint64 maxExact = 9007199254740991LL;
using Schema = QHash<QString, QString>;

const Schema client{{u"create"_s, u"invite nextSecret white initialMs incrementMs"_s},
    {u"claim"_s, u"room invite nextSecret"_s}, {u"resume"_s, u"room secret nextSecret"_s},
    {u"ready"_s, u"room game assignment"_s}, {u"cancel"_s, u"room game"_s}, {u"sync"_s, u"room game"_s},
    {u"move"_s, u"room game base uci offer"_s}, {u"accept"_s, u"room game base"_s},
    {u"resign"_s, u"room game base"_s}, {u"rematch"_s, u"room game base"_s}};
const Schema server{{u"bound"_s, u"id room seat"_s},
    {u"state"_s,
        u"room game parent assignment serial phase white initialMs incrementMs ready votes rev moves offers whiteMs blackMs result reason"_s},
    {u"receipt"_s, u"id room game serial rev"_s}, {u"clock"_s, u"room game rev leftMs"_s},
    {u"error"_s, u"id code"_s}};

bool digits(const QString& s, int length)
{
    return s.size() == length && std::all_of(s.begin(), s.end(), [](QChar c) {
        return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
    });
}

bool validMove(const QString& move)
{
    static const QRegularExpression syntax(u"^[a-h][1-8][a-h][1-8][qrbn]?$"_s);
    return syntax.match(move).hasMatch() && move.left(2) != move.mid(2, 2);
}

bool seatName(const QString& value)
{
    return value == u"creator" || value == u"guest";
}

bool field(const QString& key, const QJsonValue& value, bool state)
{
    const QString s = value.toString();
    const qint64 n = value.toInteger(-1);
    if (key == u"white" || key == u"seat")
        return seatName(s);
    if (key == u"ready" || key == u"votes") {
        auto a = value.toArray();
        if (!value.isArray() || a.size() > 2)
            return false;
        for (const auto item : a)
            if (!seatName(item.toString()))
                return false;
        return a.size() != 2 || a.at(0) != a.at(1);
    }
    if (key == u"moves" || key == u"offers") {
        const auto a = value.toArray();
        if (!value.isArray() || a.size() > kMaxPlies)
            return false;
        int last = 0;
        for (const auto& item : a) {
            if (key == u"moves") {
                if (!validMove(item.toString()))
                    return false;
            } else {
                const int ply = item.toInt(-1);
                if (ply <= last || ply > kMaxPlies)
                    return false;
                last = ply;
            }
        }
        return true;
    }
    if (key == u"offer")
        return value.isBool();
    if (key == u"uci")
        return validMove(s);
    if (key == u"initialMs" || key == u"incrementMs")
        return n >= 0 && n % 1000 == 0 && n <= (key == u"initialMs" ? 86400000 : 3600000);
    if (key == u"rev" || key == u"base")
        return n >= 0 && n <= kMaxPlies + 1;
    if (key == u"serial" || key.endsWith(u"Ms"))
        return n >= 0 && n <= maxExact;
    if (key == u"invite" || key == u"secret" || key == u"nextSecret")
        return digits(s, 64);
    if (key == u"phase")
        return s == u"waiting" || s == u"live" || s == u"final" || s == u"closed";
    if (key == u"reason")
        return s == u"mate" || s == u"draw" || s == u"flag" || s == u"resign" || s == u"accepted"
            || s == u"aborted" || s == u"cancelled" || s == u"none";
    if (key == u"result")
        return s == u"*" || s == u"1-0" || s == u"0-1" || s == u"1/2-1/2";
    if (key == u"code")
        return s == u"busy" || s == u"unavailable" || s == u"illegal" || s == u"conflict" || s == u"closed";
    if (state && (key == u"parent" || key == u"assignment") && value.isString() && s.isEmpty())
        return true;
    return digits(s, 32);
}

bool schema(const Message& m, Direction direction)
{
    const bool inbound = direction == Direction::ToServer;
    const auto& types = inbound ? client : server;
    const auto op = m.value(u"type").toString();
    if (m.value(u"v").toInt() != 1 || !types.contains(op))
        return false;
    auto keys = types.value(op).split(u' ');
    if (inbound)
        keys.append(u"id"_s);
    if (m.size() != keys.size() + 2)
        return false;
    for (const auto& k : keys)
        if (!field(k, m.value(k), op == u"state"))
            return false;
    if (m.contains(u"initialMs") && !m.value(u"initialMs").toInt() && m.value(u"incrementMs").toInt())
        return false;
    return !m.contains(u"nextSecret")
        || (m.value(u"nextSecret") != m.value(u"invite") && m.value(u"nextSecret") != m.value(u"secret"));
}

// The profile has no nested objects, escapes or nonintegral numbers.
// Count members before Qt can collapse duplicate names.
bool shape(const QByteArray& data, bool requestFrame, qsizetype& fields)
{
    bool quoted = false, array = false, object = false;
    bool number = false;
    for (const char c : data) {
        if (c < 32 || c > 126 || c == '\\')
            return false;
        if (c == '"')
            quoted = !quoted;
        if (quoted)
            continue;
        if (c == '{') {
            if (object || array)
                return false;
            object = true;
        }
        if (c == ':')
            ++fields;
        if (c == '[') {
            if (requestFrame || array || !object)
                return false;
            array = true;
        }
        if (c == ']')
            array = false;
        if (c == '-' || c == '+' || c == '.' || c == 'E' || (number && c == 'e'))
            return false;
        number = (c >= '0' && c <= '9');
    }
    return object && !quoted && !array;
}

bool prefix(const QJsonArray& first, const QJsonArray& second)
{
    if (first.size() > second.size())
        return false;
    for (qsizetype i = 0; i < first.size(); ++i)
        if (first[i] != second[i])
            return false;
    return true;
}

} // namespace

QString randomHex(int bytes)
{
    QByteArray data(bytes, Qt::Uninitialized);
    if (RAND_priv_bytes(reinterpret_cast<unsigned char*>(data.data()), bytes) != 1)
        throw std::runtime_error("Secure random source unavailable");
    return QString::fromLatin1(data.toHex());
}

QByteArray encode(const Message& message)
{
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}

std::optional<Message> decode(const QByteArray& data, Direction direction)
{
    const bool inbound = direction == Direction::ToServer;
    qsizetype fields = 0;
    if (data.size() > (inbound ? kRequestBytes : kResponseBytes) || !shape(data, inbound, fields))
        return {};
    const auto message = QJsonDocument::fromJson(data).object();
    if (message.size() != fields || !schema(message, direction))
        return {};
    return message;
}

Message request(const QString& type)
{
    return {{u"type"_s, type}, {u"v"_s, 1}, {u"id"_s, randomHex()}};
}
Message reply(const QString& type, const Message& command)
{
    return {{u"type"_s, type}, {u"v"_s, 1}, {u"id"_s, command.value(u"id")}};
}
QString otherSeat(const QString& seat)
{
    return seat == u"creator" ? u"guest"_s : u"creator"_s;
}
QString mover(const Message& state)
{
    const auto white = state.value(u"white").toString();
    return state.value(u"moves").toArray().size() % 2 ? otherSeat(white) : white;
}
QString timeField(chess::Color side)
{
    return side == chess::Color::White ? u"whiteMs"_s : u"blackMs"_s;
}

bool validateState(const Message& m, chess::Game& game)
{
    if (!schema(m, Direction::ToClient) || m.value(u"type") != u"state"_s)
        return false;
    const auto moves = m.value(u"moves").toArray();
    const auto offers = m.value(u"offers").toArray();
    const auto phase = m.value(u"phase").toString();
    const auto reason = m.value(u"reason").toString();
    const auto result = m.value(u"result").toString();
    const auto ready = m.value(u"ready").toArray();
    const auto votes = m.value(u"votes").toArray();
    const int rev = m.value(u"rev").toInt();
    const qint64 initial = m.value(u"initialMs").toInteger(), inc = m.value(u"incrementMs").toInteger();
    const auto n = moves.size();
    const bool lobby = phase == u"waiting" || phase == u"closed";
    if (ready.size() > 1 || votes.size() > 1 || m.value(u"serial").toInteger() < 1
        || m.value(u"game") == m.value(u"parent") || m.value(u"serial").toInteger() < rev
        || (m.value(u"assignment").toString().isEmpty() && (!lobby || !ready.isEmpty()))
        || (!ready.isEmpty() && phase != u"waiting")
        || (!votes.isEmpty() && (phase != u"final" || reason == u"aborted"))
        || (!offers.isEmpty() && offers.last().toInt() > n))
        return false;
    game.reset();
    for (const auto& item : moves)
        if (game.isOver() || !game.playUci(item.toString().toStdString()))
            return false;
    for (auto side : {chess::Color::White, chess::Color::Black}) {
        const auto ms = m.value(timeField(side)).toInteger();
        const auto count = (n + (side == chess::Color::White ? 1 : 0)) / 2;
        const bool finishedTurn = phase == u"final" && side == game.sideToMove()
            && (reason == u"flag" || reason == u"accepted" || reason == u"resign");
        if ((count == 0 && !finishedTurn && ms != initial)
            || (count > 0 && !finishedTurn && initial && ms <= inc) || ms > initial + count * inc
            || (lobby && ms != initial)
            || (initial && ms == 0 && !(reason == u"flag" && game.sideToMove() == side)))
            return false;
    }
    if (lobby)
        return n == 0 && rev == 0 && result == u"*"
            && (phase == u"waiting" ? reason == u"none" : reason == u"cancelled");
    if (phase == u"live")
        return reason == u"none" && result == u"*" && rev == n && !game.isOver();
    if (game.isOver()) {
        const bool mate = game.terminalReason() == chess::TerminalReason::Checkmate;
        return (offers.isEmpty() || offers.last().toInt() < n) && rev == n
            && (mate ? reason == u"mate" : reason == u"draw")
            && result == QString::fromStdString(chess::pgn::resultToken(game));
    }
    if (rev != n + 1)
        return false;
    if (reason == u"aborted")
        return result == u"*";
    if (reason == u"accepted")
        return !offers.isEmpty() && offers.last().toInt() == n && result == u"1/2-1/2";
    if (reason != u"resign" && reason != u"flag")
        return false;
    if (reason == u"flag" && (!initial || m.value(timeField(game.sideToMove())).toInteger() != 0))
        return false;
    const auto why
        = reason == u"flag" ? chess::timeoutReason(game.position()) : chess::TerminalReason::Resignation;
    return result
        == QString::fromStdString(chess::pgn::resultToken(chess::outcomeFor(why, game.sideToMove())));
}

Replica::Change Replica::apply(const Message& next, bool voted)
{
    if (!state_.isEmpty()) {
        const auto serial = next.value(u"serial").toInteger(-1);
        const auto previous = state_.value(u"serial").toInteger();
        if (serial == previous && next == state_)
            return Change::Duplicate;
        if (serial <= previous || next.value(u"room") != state_.value(u"room"))
            return Change::Invalid;
        for (auto key : {u"initialMs", u"incrementMs"})
            if (next.value(key) != state_.value(key))
                return Change::Invalid;
        const auto phase = state_.value(u"phase").toString();
        if (state_.value(u"game") != next.value(u"game")) {
            if (!voted || phase != u"final" || state_.value(u"reason") == u"aborted"_s
                || next.value(u"phase") != u"waiting"_s || next.value(u"parent") != state_.value(u"game")
                || next.value(u"white") == state_.value(u"white")
                || next.value(u"assignment").toString().isEmpty()
                || next.value(u"assignment") == state_.value(u"assignment"))
                return Change::Invalid;
        } else {
            for (auto key : {u"white", u"parent"})
                if (next.value(key) != state_.value(key))
                    return Change::Invalid;
            if (!state_.value(u"assignment").toString().isEmpty()
                && next.value(u"assignment") != state_.value(u"assignment"))
                return Change::Invalid;
            if (phase == u"live" && next.value(u"phase") != u"live"_s && next.value(u"phase") != u"final"_s)
                return Change::Invalid;
            if (phase == u"final" || phase == u"closed") {
                Message old = state_, current = next;
                for (auto key : {u"serial"_s, u"votes"_s}) {
                    old.remove(key);
                    current.remove(key);
                }
                if (old != current
                    || !prefix(state_.value(u"votes").toArray(), next.value(u"votes").toArray()))
                    return Change::Invalid;
            }
            const auto oldMoves = state_.value(u"moves").toArray();
            const auto newMoves = next.value(u"moves").toArray();
            const auto oldOffers = state_.value(u"offers").toArray();
            const auto newOffers = next.value(u"offers").toArray();
            if (next.value(u"rev").toInt() < state_.value(u"rev").toInt() || !prefix(oldMoves, newMoves)
                || !prefix(oldOffers, newOffers))
                return Change::Invalid;
            if (newOffers.size() > oldOffers.size() && newOffers[oldOffers.size()].toInt() <= oldMoves.size())
                return Change::Invalid;
            for (auto side : {chess::Color::White, chess::Color::Black}) {
                const int offset = side == chess::Color::White ? 1 : 0;
                const auto increments = (newMoves.size() + offset) / 2 - (oldMoves.size() + offset) / 2;
                const auto before = state_.value(timeField(side)).toInteger();
                const auto after = next.value(timeField(side)).toInteger();
                const auto why = next.value(u"reason").toString();
                const bool adjudicated = why == u"resign" || why == u"accepted" || why == u"flag";
                const bool activeAfter = (newMoves.size() % 2 == 0) == (side == chess::Color::White);
                if ((increments == 0 && (!activeAfter || !adjudicated) && before != after)
                    || after > before + increments * state_.value(u"incrementMs").toInteger()
                    || (next.value(u"rev") == state_.value(u"rev") && before != after))
                    return Change::Invalid;
            }
        }
    }
    chess::Game candidate;
    if (!validateState(next, candidate))
        return Change::Invalid;
    state_ = next;
    game_ = std::move(candidate);
    return Change::Applied;
}
} // namespace cines::net

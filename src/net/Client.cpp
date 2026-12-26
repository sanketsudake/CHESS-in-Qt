#include "Client.hpp"
#include "chess/Pgn.hpp"
#include <QNetworkProxy>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QWebSocketHandshakeOptions>

namespace cines::net {
using namespace Qt::StringLiterals;
Client::Client(QObject* parent)
    : QObject(parent)
{
    retry_.setSingleShot(true);
    watchdog_.setSingleShot(true);
    connect(&retry_, &QTimer::timeout, this, &Client::reconnect);
    connect(&watchdog_, &QTimer::timeout, this, &Client::lost);
}
Client::~Client()
{
    clearSocket();
}

void Client::create(const Endpoint& endpoint, const QString& invite, bool white, int seconds, int increment)
{
    if (socket_ || !room_.isEmpty() || stopped_)
        return;
    endpoint_ = endpoint;
    seat_ = u"creator"_s;
    auto command = request(u"create"_s);
    command.insert(u"white"_s, white ? u"creator"_s : u"guest"_s);
    command.insert(u"invite"_s, invite);
    command.insert(u"initialMs"_s, static_cast<qint64>(seconds) * 1000);
    command.insert(u"incrementMs"_s, static_cast<qint64>(increment) * 1000);
    open(command);
}
void Client::join(const Invitation& invitation)
{
    if (socket_ || !room_.isEmpty() || stopped_)
        return;
    endpoint_ = invitation.endpoint;
    room_ = invitation.room;
    seat_ = u"guest"_s;
    auto command = request(u"claim"_s);
    command.insert(u"invite"_s, invitation.invite);
    command.insert(u"room"_s, room_);
    open(command);
}

bool Client::canResume() const
{
    return !stopped_ && !room_.isEmpty() && !secret_.isEmpty() && state().value(u"phase") != u"closed"_s;
}
void Client::reconnect()
{
    if (!canResume() || socket_)
        return;
    auto command = request(u"resume"_s);
    command.insert(u"secret"_s, secret_);
    command.insert(u"room"_s, room_);
    open(command);
}

void Client::clearSocket()
{
    retry_.stop();
    watchdog_.stop();
    if (socket_) {
        socket_->disconnect(this);
        socket_->abort();
        socket_->deleteLater();
        socket_ = nullptr;
    }
    synced_ = false;
    bound_ = false;
    resyncing_ = false;
}

void Client::leave()
{
    stopped_ = true;
    clearSocket();
    secret_.clear();
    proposed_.clear();
    fallback_.clear();
    login_ = {};
    pending_ = {};
}

void Client::fail(const QString& reason)
{
    leave();
    emit changed();
    emit notice(reason);
}

void Client::lost()
{
    if (!socket_)
        return;
    clearSocket();
    if (!login_.isEmpty() && !proposed_.isEmpty()) {
        // Only a previously sent exchange has an uncertain outcome.
        if (++uncertain_ > 1) {
            fail(tr("The seat could not be recovered safely."));
            return;
        }
        fallback_ = secret_;
        secret_ = proposed_;
    }
    proposed_.clear();
    login_ = {};
    if (state().value(u"phase") == u"closed"_s || state().value(u"reason") == u"aborted"_s) {
        leave();
        emit changed();
        return;
    }
    if (!canResume()) {
        fail(tr("Connection failed. Verify the host and invitation."));
        return;
    }
    retry_.start(backoff_ * 1000 + QRandomGenerator::global()->bounded(250));
    backoff_ = qMin(30, backoff_ * 2);
    emit changed();
    emit notice(tr("Connection lost. Trying to reconnect…"));
}

void Client::open(Message command)
{
    if (!endpoint_.valid() || !enableTls()) {
        fail(tr("This endpoint or TLS backend is unavailable."));
        return;
    }
    retry_.stop();
    login_ = std::move(command);
    auto* ws = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    socket_ = ws;
    received_ = 0;
    inbound_.start();
    ws->setProxy(QNetworkProxy::NoProxy);
    ws->setSslConfiguration(endpoint_.clientTls());
    ws->setMaxAllowedIncomingFrameSize(kResponseBytes);
    ws->setMaxAllowedIncomingMessageSize(kResponseBytes);
    ws->setReadBufferSize(kResponseBytes + 1024);
    connect(ws, &QWebSocket::connected, this, [this, ws] {
        if (ws != socket_)
            return;
        if (ws->requestUrl() != endpoint_.url() || ws->subprotocol() != u"cines.v1"
            || !endpoint_.verified(ws->sslConfiguration())) {
            fail(tr("The server identity does not match the invitation."));
            return;
        }
        proposed_ = randomHex(32);
        login_.insert(u"nextSecret"_s, proposed_);
        send(login_);
    });
    connect(ws, &QWebSocket::sslErrors, this, [this, ws] {
        if (ws == socket_)
            fail(tr("Certificate verification failed."));
    });
    connect(ws, &QWebSocket::binaryMessageReceived, this, [this, ws] {
        if (ws == socket_)
            fail(tr("Unexpected binary data."));
    });
    connect(ws, &QWebSocket::textMessageReceived, this, [this, ws](const QString& text) {
        if (ws != socket_)
            return;
        if (inbound_.elapsed() >= 1000) {
            received_ = 0;
            inbound_.restart();
        }
        if (++received_ > 64) {
            fail(tr("Too many updates from this room."));
            return;
        }
        auto packet = decode(text.toUtf8(), Direction::ToClient);
        if (!packet) {
            fail(tr("Invalid server message."));
            return;
        }
        receive(*packet);
    });
    connect(ws, &QWebSocket::disconnected, this, [this, ws] {
        if (ws == socket_)
            lost();
    });
    connect(ws, &QWebSocket::errorOccurred, this, [this, ws] {
        if (ws == socket_)
            lost();
    });
    connect(ws, &QWebSocket::pong, this, [this, ws] {
        if (ws == socket_ && synced_ && !pending())
            watchdog_.start(30000);
    });
    auto* ping = new QTimer(ws);
    connect(ping, &QTimer::timeout, ws, [ws] {
        if (ws->isValid())
            ws->ping();
    });
    ping->start(15000);
    watchdog_.start(10000);
    QWebSocketHandshakeOptions options;
    options.setSubprotocols({u"cines.v1"_s});
    QNetworkRequest req(endpoint_.url());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    ws->open(req, options);
}

void Client::send(const Message& frame)
{
    if (socket_)
        socket_->sendTextMessage(QString::fromLatin1(encode(frame)));
}

bool Client::submit(const QString& op, const QString& uci, bool offer)
{
    if (!synced_ || pending())
        return false;
    auto cmd = request(op);
    cmd.insert(u"room"_s, room_);
    cmd.insert(u"game"_s, state().value(u"game"));
    if (op == u"ready")
        cmd.insert(u"assignment"_s, state().value(u"assignment"));
    else if (op != u"cancel")
        cmd.insert(u"base"_s, state().value(u"rev"));
    if (op == u"move") {
        cmd.insert(u"uci"_s, uci);
        cmd.insert(u"offer"_s, offer);
    }
    if (!decode(encode(cmd), Direction::ToServer))
        return false;
    if (op == u"ready")
        approved_ = true;
    if (op == u"rematch")
        voted_ = true;
    ackSerial_ = -1;
    pending_ = cmd;
    watchdog_.start(10000);
    send(cmd);
    emit changed();
    return true;
}

bool Client::authorize(const Message& next) const
{
    if (next.value(u"room") != room_)
        return false;
    const auto phase = next.value(u"phase").toString();
    if (phase == u"waiting" || phase == u"closed")
        return !next.value(u"ready").toArray().contains(seat_)
            || (approved_ && state().value(u"game") == next.value(u"game"));
    if (next.value(u"votes").toArray().contains(seat_) && !voted_)
        return false;
    if (!approved_ || state().isEmpty() || next.value(u"game") != state().value(u"game"))
        return false;
    const auto moves = next.value(u"moves").toArray();
    const auto offers = next.value(u"offers").toArray();
    const bool white = next.value(u"white") == seat_;
    for (qsizetype i = state().value(u"moves").toArray().size(); i < moves.size(); ++i) {
        if ((i % 2 == 0) != white)
            continue;
        if (pending_.value(u"type") != u"move"_s || pending_.value(u"base").toInteger() != i
            || pending_.value(u"uci") != moves.at(i))
            return false;
        const bool terminalMove = i + 1 == moves.size()
            && (next.value(u"reason") == u"mate"_s || next.value(u"reason") == u"draw"_s);
        if (!terminalMove && offers.contains(static_cast<int>(i + 1)) != pending_.value(u"offer").toBool())
            return false;
    }
    if (phase == u"final" && state().value(u"phase") != u"final"_s && mover(next) == seat_) {
        const auto reason = next.value(u"reason").toString();
        if (reason == u"resign" && pending_.value(u"type") != u"resign"_s)
            return false;
        if (reason == u"accepted" && pending_.value(u"type") != u"accept"_s)
            return false;
    }
    return true;
}

void Client::receive(const Message& frame)
{
    const auto op = frame.value(u"type").toString();
    if (!bound_) {
        if (frame.value(u"id") != login_.value(u"id")) {
            fail(tr("Unmatched authentication response."));
            return;
        }
        if (op == u"error" && frame.value(u"code") == u"unavailable"_s && !fallback_.isEmpty()) {
            clearSocket();
            secret_ = fallback_;
            fallback_.clear();
            proposed_.clear();
            reconnect();
            return;
        }
        if (op != u"bound" || frame.value(u"seat") != seat_
            || (!room_.isEmpty() && frame.value(u"room") != room_)) {
            fail(tr("The invitation or seat is unavailable."));
            return;
        }
        room_ = frame.value(u"room").toString();
        secret_ = proposed_;
        proposed_.clear();
        fallback_.clear();
        login_ = {};
        bound_ = true;
        uncertain_ = 0;
        return;
    }
    if (op == u"error") {
        if (frame.value(u"id") != pending_.value(u"id")) {
            fail(tr("Unexpected error response."));
            return;
        }
        if (pending_.value(u"type") == u"ready"_s)
            approved_ = false;
        if (pending_.value(u"type") == u"rematch"_s)
            voted_ = false;
        pending_ = {};
        watchdog_.start(30000);
        emit notice(tr("The room declined this action."));
        emit changed();
        return;
    }
    if (frame.value(u"room") != room_) {
        fail(tr("Wrong room."));
        return;
    }
    if (op == u"receipt") {
        if (!pending() || frame.value(u"id") != pending_.value(u"id")
            || frame.value(u"game") != pending_.value(u"game"))
            fail(tr("Unmatched receipt."));
        else
            ackSerial_ = frame.value(u"serial").toInteger();
        return;
    }
    if (op == u"clock") {
        if (!synced_ || frame.value(u"game") != state().value(u"game")
            || frame.value(u"rev") != state().value(u"rev") || state().value(u"phase") != u"live"_s
            || !state().value(u"initialMs").toInt())
            return;
        const auto left = frame.value(u"leftMs").toInteger();
        if (left <= time(game().sideToMove())) {
            activeMs_ = left;
            emit clockChanged();
        }
        return;
    }
    if (op != u"state") {
        fail(tr("Expected a room update."));
        return;
    }
    const auto oldGame = state().value(u"game");
    const auto oldRev = state().value(u"rev");
    const auto change = authorize(frame) ? replica_.apply(frame, voted_) : Replica::Change::Invalid;
    if (change == Replica::Change::Invalid) {
        if (resyncing_ || state().isEmpty()) {
            fail(tr("Inconsistent game history."));
            return;
        }
        resyncing_ = true;
        synced_ = false;
        auto sync = request(u"sync"_s);
        sync.insert(u"room"_s, room_);
        sync.insert(u"game"_s, oldGame);
        watchdog_.start(5000);
        send(sync);
        emit changed();
        return;
    }
    if (frame.value(u"game") != oldGame) {
        approved_ = false;
        voted_ = false;
        activeMs_ = -1;
    }
    if (frame.value(u"rev") != oldRev)
        activeMs_ = -1;
    // A broadcast from the other seat can arrive before our own receipt.
    const bool rebound = !synced_ && !resyncing_;
    if (rebound || (ackSerial_ >= 0 && frame.value(u"serial").toInteger() >= ackSerial_))
        pending_ = {};
    if (frame.value(u"phase") == u"waiting"_s && !frame.value(u"ready").toArray().contains(seat_) && rebound)
        approved_ = false;
    synced_ = true;
    resyncing_ = false;
    backoff_ = 1;
    if (!pending())
        watchdog_.start(30000);
    emit changed();
}
QByteArray Client::finalPgn() const
{
    if (state().value(u"phase") != u"final"_s)
        return {};
    chess::pgn::Tags tags;
    tags.event
        = state().value(u"reason") == u"aborted"_s ? "CINES private game (aborted)" : "CINES private game";
    const auto token = state().value(u"result").toString();
    for (const auto outcome : {chess::Outcome::WhiteWins, chess::Outcome::BlackWins, chess::Outcome::Draw,
             chess::Outcome::Ongoing}) {
        if (token == QString::fromStdString(chess::pgn::resultToken(outcome))) {
            tags.adjudication = outcome;
            return QByteArray::fromStdString(chess::pgn::serialise(game(), tags));
        }
    }
    return {};
}

qint64 Client::time(chess::Color side) const
{
    if (side == game().sideToMove() && activeMs_ >= 0 && state().value(u"phase") == u"live"_s)
        return activeMs_;
    return state().value(timeField(side)).toInteger();
}
} // namespace cines::net

#include "Server.hpp"

#include <QDateTime>
#include <QPointer>
#include <QSet>
#include <QSslKey>
#include <QSslSocket>
#include <QWebSocket>
#include <QWebSocketCorsAuthenticator>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
bool upgradeAllowed(const QByteArray& request)
{
    const auto lines = request.split('\n');
    if (lines.size() > 32 || lines.first() != "GET /cines/v1 HTTP/1.1\r")
        return false;
    QSet<QByteArray> seen;
    for (qsizetype i = 1; i < lines.size() - 2; ++i) {
        const auto& line = lines.at(i);
        const auto colon = line.indexOf(':');
        if (colon < 1 || !line.endsWith('\r'))
            return false;
        const auto name = line.left(colon).toLower();
        for (char c : name)
            if ((c < 'a' || c > 'z') && c != '-' && (c < '0' || c > '9'))
                return false;
        if (seen.contains(name) || name == "origin" || name == "cookie" || name == "authorization"
            || name == "proxy-authorization" || name == "sec-websocket-extensions" || name == "content-length"
            || name == "transfer-encoding")
            return false;
        seen.insert(name);
        if (name == "sec-websocket-protocol" && line.mid(colon + 1).trimmed() != "cines.v1")
            return false;
    }
    return seen.contains("sec-websocket-protocol") && seen.contains("host");
}

void send(QWebSocket* socket, const Message& message)
{
    const auto bytes = encode(message);
    if (bytes.size() > kResponseBytes || socket->bytesToWrite() + bytes.size() > 256 * 1024) {
        socket->abort();
        return;
    }
    socket->sendTextMessage(QString::fromLatin1(bytes));
}
} // namespace

bool Server::Rate::take(qint64 now, int limit, qint64 period)
{
    if (now - since >= period) {
        since = now;
        count = 0;
    }
    if (count >= limit)
        return false;
    ++count;
    return true;
}

Server::Server(const QString& database)
    : db_(database)
    , upgrade_(u"CINES"_s, QWebSocketServer::SecureMode)
{
    elapsed_.start();
    origin_ = QDateTime::currentMSecsSinceEpoch();
    upgrade_.setSupportedSubprotocols({u"cines.v1"_s});
    upgrade_.setHandshakeTimeout(5000);
    connect(&upgrade_, &QWebSocketServer::newConnection, this, &Server::acceptSocket);
    connect(&upgrade_, &QWebSocketServer::originAuthenticationRequired, this,
        [](QWebSocketCorsAuthenticator* a) { a->setAllowed(a->origin().isEmpty()); });
    connect(&timer_, &QTimer::timeout, this, &Server::service);
}
Server::~Server()
{
    timer_.stop();
    close();
    for (auto* s : peers_.keys()) {
        s->disconnect(this);
        s->abort();
    }
}
qint64 Server::now() const
{
    return origin_ + elapsed_.elapsed();
}

bool Server::clockJump(qint64 timestamp) const
{
    return qAbs(QDateTime::currentMSecsSinceEpoch() - timestamp - lastSkew_) > 2000;
}

// Notify a connected guest before the LAN host releases the temporary room.
void Server::finishHosting()
{
    if (!lan_ || stopping_)
        return;
    stopping_ = true;
    close();
    timer_.stop();
    for (const auto& room : rooms_.values()) {
        room->tick(true);
        if (healthy())
            publish(*room);
    }
    for (auto* socket : peers_.keys())
        socket->close();
}

bool Server::start(
    const QHostAddress& address, quint16 port, const Identity& identity, const QString& lanInvite)
{
    if (!healthy() || isListening() || identity.tls.localCertificate().isNull()
        || identity.tls.privateKey().isNull())
        return false;
    lan_ = !lanInvite.isEmpty();
    if (lan_ && !privateAddress(address))
        return false;
    lanInvite_ = lanInvite;
    tls_ = identity.tls;
    upgrade_.setSslConfiguration(tls_);
    for (const auto& data : db_.load()) {
        auto room = std::make_shared<Room>(db_, [this] { return now(); });
        if (!room->recover(data))
            return false;
        const auto id = room->state().value(u"room").toString();
        if (room->expired()) {
            if (!db_.forget(id))
                return false;
        } else
            rooms_.insert(id, room);
    }
    if (!healthy() || !listen(address, port))
        return false;
    timer_.start(100);
    return true;
}

void Server::incomingConnection(qintptr handle)
{
    auto* s = new QSslSocket(this);
    connect(s, &QAbstractSocket::disconnected, s, &QObject::deleteLater);
    if (!s->setSocketDescriptor(handle)) {
        s->deleteLater();
        return;
    }
    const auto ip = s->peerAddress();
    const auto t = now();
    // Qt can take ownership of the TLS transport during the upgrade.
    // Guarded pointers expire without relying on destroyed-signal delivery.
    const auto gone = [](const QPointer<QObject>& socket) { return socket.isNull(); };
    transports_.removeIf(gone);
    if (!healthy() || transports_.size() >= 128 || (!sources_.contains(ip) && sources_.size() >= 1024)
        || !admissions_.take(t, 100, 1000) || (lan_ && !privateAddress(ip))) {
        s->abort();
        return;
    }
    auto& source = sources_[ip];
    source.last = t;
    source.sockets.removeIf(gone);
    if (source.sockets.size() >= 8 || !source.attempts.take(t, 10, 60000)) {
        s->abort();
        return;
    }
    source.sockets.append(s);
    transports_.append(s);
    s->setSslConfiguration(tls_);
    s->setReadBufferSize(8193);
    QTimer::singleShot(5000, s, [s] {
        if (!s->property("upgraded").toBool())
            s->abort();
    });
    connect(s, &QSslSocket::readyRead, this, [this, s] {
        if (!s->isEncrypted() || s->sessionProtocol() != QSsl::TlsV1_3) {
            s->abort();
            return;
        }
        const auto header = s->peek(8193);
        if (header.size() > 8192) {
            s->abort();
            return;
        }
        const auto end = header.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        if (end + 4 != header.size() || !upgradeAllowed(header)) {
            s->abort();
            return;
        }
        s->setProperty("upgraded", true);
        QObject::disconnect(s, &QSslSocket::readyRead, this, nullptr);
        upgrade_.handleConnection(s);
        if (s->bytesAvailable() > 0)
            QMetaObject::invokeMethod(s, "readyRead", Qt::QueuedConnection);
    });
    s->startServerEncryption();
}

void Server::acceptSocket()
{
    auto* socket = upgrade_.nextPendingConnection();
    if (!socket)
        return;
    socket->setParent(this);
    socket->setMaxAllowedIncomingFrameSize(kRequestBytes);
    socket->setMaxAllowedIncomingMessageSize(kRequestBytes);
    socket->setReadBufferSize(8192);
    connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
    if (socket->subprotocol() != u"cines.v1" || socket->requestUrl().path() != u"/cines/v1"
        || socket->requestUrl().hasQuery() || !socket->origin().isEmpty()) {
        socket->abort();
        return;
    }
    Peer peer;
    peer.handle = ++sequence_;
    peer.lastRead = now();
    peers_.insert(socket, peer);
    connect(socket, &QWebSocket::disconnected, this, [this, socket] { disconnectPeer(socket); });
    connect(socket, &QWebSocket::binaryMessageReceived, this, [socket] { socket->abort(); });
    connect(socket, &QWebSocket::textMessageReceived, this,
        [this, socket](const QString& text) { read(socket, text.toUtf8()); });
    connect(socket, &QWebSocket::pong, this, [this, socket] {
        if (peers_.contains(socket))
            peers_[socket].lastRead = now();
    });
    QTimer::singleShot(5000, this, [this, weak = QPointer<QWebSocket>(socket)] {
        if (weak && peers_.contains(weak) && peers_.value(weak).room.isEmpty())
            weak->abort();
    });
}

void Server::read(QWebSocket* socket, const QByteArray& bytes)
{
    // A queued message may run before the first timer callback after wake.
    if (!stopping_ && clockJump(now()))
        service();
    if (stopping_ || !healthy() || !peers_.contains(socket))
        return;
    auto& peer = peers_[socket];
    const auto t = now();
    if (!peer.input.take(t, 10, 1000)) {
        socket->abort();
        return;
    }
    peer.lastRead = t;
    const auto command = decode(bytes, Direction::ToServer);
    if (!command) {
        socket->abort();
        return;
    }
    const auto op = command->value(u"type").toString();
    const bool login = peer.room.isEmpty();
    if (login != (op == u"create" || op == u"claim" || op == u"resume")
        || (op == u"sync" && !peer.sync.take(t, 2, 1000))) {
        socket->abort();
        return;
    }
    auto room = rooms_.value(login ? command->value(u"room").toString() : peer.room);
    if (op == u"create" && rooms_.size() < (lan_ ? 1 : 256)
        && (!lan_ || command->value(u"invite").toString() == lanInvite_)
        && sources_[socket->peerAddress()].creates.take(t, 3, 60000)) {
        room = std::make_shared<Room>(db_, [this] { return now(); });
    }
    const auto before = room ? room->state().value(u"serial") : QJsonValue();
    Message answer;
    if (room)
        answer = room->execute(peer.handle, *command);
    else {
        answer = reply(u"error"_s, *command);
        answer.insert(u"code"_s, u"unavailable"_s);
    }
    if (!healthy()) {
        stopOnError();
        return;
    }
    if (login && answer.value(u"type") == u"bound"_s) {
        peer.room = answer.value(u"room").toString();
        if (op == u"create") {
            rooms_.insert(peer.room, room);
            lanInvite_.clear();
        }
    }
    const bool unbound = peer.room.isEmpty();
    send(socket, answer);
    if (unbound) {
        if (room && room->state().value(u"serial") != before)
            publish(*room);
        socket->close();
        return;
    }
    if (!room)
        return;
    if (room->state().value(u"serial") != before)
        publish(*room);
    else if (peers_.contains(socket) && !room->seat(peers_.value(socket).handle).isEmpty()) {
        if (op != u"sync")
            send(socket, room->state());
        if (const auto sample = room->sample(); !sample.isEmpty() && peers_.contains(socket))
            send(socket, sample);
    }
}

void Server::disconnectPeer(QWebSocket* socket)
{
    auto peer = peers_.take(socket);
    const auto room = rooms_.value(peer.room);
    if (room && !room->seat(peer.handle).isEmpty()) {
        const auto serial = room->state().value(u"serial");
        room->detach(peer.handle);
        if (serial != room->state().value(u"serial"))
            publish(*room);
    }
}

void Server::publish(Room& room)
{
    const auto snapshot = room.state();
    const auto clock = room.sample();
    for (auto* socket : peers_.keys()) {
        const auto peer = peers_.value(socket);
        if (peer.room != snapshot.value(u"room").toString())
            continue;
        if (room.seat(peer.handle).isEmpty()) {
            socket->abort();
            continue;
        }
        send(socket, snapshot);
        if (!clock.isEmpty() && peers_.contains(socket))
            send(socket, clock);
    }
}

void Server::stopOnError()
{
    failed_ = true;
    close();
    timer_.stop();
    for (auto* socket : peers_.keys())
        socket->abort();
}

void Server::service()
{
    const auto t = now();
    const bool lost = clockJump(t);
    lastSkew_ = QDateTime::currentMSecsSinceEpoch() - t;
    const bool sample = t - lastSample_ >= 1000;
    if (sample)
        lastSample_ = t;
    for (const auto& room : rooms_.values()) {
        const auto old = room->state().value(u"serial");
        room->tick(lost);
        if (!healthy()) {
            stopOnError();
            return;
        }
        if (old != room->state().value(u"serial"))
            publish(*room);
        if (room->expired()) {
            const auto id = room->state().value(u"room").toString();
            rooms_.remove(id);
            for (auto* socket : peers_.keys())
                if (peers_.value(socket).room == id)
                    socket->close();
            if (!db_.forget(id)) {
                stopOnError();
                return;
            }
        }
    }
    if (!sample)
        return;
    for (auto* socket : peers_.keys()) {
        const auto peer = peers_.value(socket);
        const auto room = rooms_.value(peer.room);
        if (t - peer.lastRead >= 30000) {
            socket->abort();
            continue;
        }
        if (t - peer.lastRead >= 15000)
            socket->ping();
        if (room && !room->seat(peer.handle).isEmpty()) {
            const auto update = room->sample();
            if (!update.isEmpty())
                send(socket, update);
        }
    }
    sources_.removeIf([t](QHash<QHostAddress, Source>::iterator it) {
        it->sockets.removeIf([](const QPointer<QObject>& socket) { return socket.isNull(); });
        return it->sockets.isEmpty() && t - it->last >= 60000;
    });
}
} // namespace cines::net

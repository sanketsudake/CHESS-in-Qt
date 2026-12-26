#pragma once
#include "Pairing.hpp"
#include "Room.hpp"
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QTcpServer>
#include <QTimer>
#include <QWebSocketServer>
#include <memory>

namespace cines::net {
class Server final : public QTcpServer {
public:
    explicit Server(const QString& database);
    ~Server() override;
    bool start(
        const QHostAddress& address, quint16 port, const Identity& identity, const QString& lanInvite = {});
    void finishHosting();
    bool healthy() const { return db_.healthy() && !failed_; }

protected:
    void incomingConnection(qintptr handle) override;

private:
    struct Rate {
        qint64 since = 0;
        int count = 0;
        bool take(qint64 now, int limit, qint64 period);
    };
    struct Peer {
        Connection handle = 0;
        QString room;
        qint64 lastRead = 0;
        Rate input;
        Rate sync;
    };
    struct Source {
        Rate attempts;
        Rate creates;
        QList<QPointer<QObject>> sockets;
        qint64 last = 0;
    };
    qint64 now() const;
    bool clockJump(qint64 timestamp) const;
    void acceptSocket();
    void read(QWebSocket* socket, const QByteArray& bytes);
    void disconnectPeer(QWebSocket* socket);
    void publish(Room& room);
    void service();
    void stopOnError();

    Storage db_;
    QWebSocketServer upgrade_;
    QSslConfiguration tls_;
    QTimer timer_;
    QElapsedTimer elapsed_;
    qint64 origin_ = 0;
    qint64 lastSample_ = 0;
    qint64 lastSkew_ = 0;
    QString lanInvite_;
    bool lan_ = false;
    bool failed_ = false;
    bool stopping_ = false;
    Connection sequence_ = 0;
    QHash<QString, std::shared_ptr<Room>> rooms_;
    QHash<QWebSocket*, Peer> peers_;
    QHash<QHostAddress, Source> sources_;
    Rate admissions_;
    QList<QPointer<QObject>> transports_;
};
} // namespace cines::net

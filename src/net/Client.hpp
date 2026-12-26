#pragma once
#include "Pairing.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QWebSocket>

namespace cines::net {
class Client final : public QObject {
    Q_OBJECT
public:
    explicit Client(QObject* parent = nullptr);
    ~Client() override;
    void create(const Endpoint& endpoint, const QString& invite, bool white, int seconds, int increment);
    void join(const Invitation& invitation);
    void reconnect();
    void leave();
    bool submit(const QString& op, const QString& uci = {}, bool offer = false);
    bool connected() const { return synced_; }
    bool pending() const { return !pending_.isEmpty(); }
    bool canResume() const;
    const QString& seat() const { return seat_; }
    const Message& state() const { return replica_.state(); }
    const chess::Game& game() const { return replica_.game(); }
    QByteArray finalPgn() const;
    qint64 time(chess::Color side) const;
signals:
    void changed();
    void clockChanged();
    void notice(const QString& text);

private:
    void open(Message command);
    void receive(const Message& frame);
    void lost();
    void fail(const QString& reason);
    bool authorize(const Message& next) const;
    void send(const Message& frame);
    void clearSocket();

    Endpoint endpoint_;
    QString room_;
    QString seat_;
    QString secret_;
    QString proposed_;
    QString fallback_;
    Message login_;
    Message pending_;
    Replica replica_;
    QPointer<QWebSocket> socket_;
    QTimer retry_;
    QTimer watchdog_;
    QElapsedTimer inbound_;
    int received_ = 0;
    int backoff_ = 1;
    qint64 ackSerial_ = -1;
    qint64 activeMs_ = -1;
    bool bound_ = false;
    bool synced_ = false;
    bool stopped_ = false;
    bool approved_ = false;
    bool voted_ = false;
    bool resyncing_ = false;
    int uncertain_ = 0;
};
} // namespace cines::net

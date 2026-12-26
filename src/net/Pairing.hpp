#pragma once
#include "Wire.hpp"

#include <QHostAddress>
#include <QSslConfiguration>
#include <QUrl>

namespace cines::net {
struct Endpoint {
    QString host;
    quint16 port = 0;
    QSslCertificate anchor;
    QByteArray pin;
    bool valid() const;
    QUrl url() const;
    QSslConfiguration clientTls() const;
    bool verified(const QSslConfiguration& tls) const;
};

struct Invitation {
    Endpoint endpoint;
    QString room;
    QString invite;
    QString card() const;
    static std::optional<Invitation> parse(const QString& card);
};

struct Identity {
    QSslConfiguration tls;
    QSslCertificate anchor;
    QByteArray pin;
};
bool privateAddress(const QHostAddress& address);
std::optional<Identity> generateIdentity(const QHostAddress& address);
std::optional<Identity> loadIdentity(const QByteArray& chain, const QByteArray& key);
bool enableTls();
} // namespace cines::net

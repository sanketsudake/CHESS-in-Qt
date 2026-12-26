#include "Pairing.hpp"
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSslKey>
#include <QSslSocket>
#include <memory>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509v3.h>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Cert = std::unique_ptr<X509, decltype(&X509_free)>;

bool extend(X509* cert, int field, const QByteArray& value)
{
    auto* ext = X509V3_EXT_conf_nid(nullptr, nullptr, field, value.constData());
    if (!ext)
        return false;
    const int ok = X509_add_ext(cert, ext, -1);
    X509_EXTENSION_free(ext);
    return ok == 1;
}

bool issue(X509* cert, EVP_PKEY* key, X509* ca, EVP_PKEY* signer, const QByteArray& host)
{
    const bool root = ca == nullptr;
    auto* name = X509_get_subject_name(cert);
    const QByteArray label = root ? QByteArrayLiteral("CINES LAN temporary root") : host;
    if (X509_set_version(cert, 2) != 1 || ASN1_INTEGER_set(X509_get_serialNumber(cert), root ? 1 : 2) != 1
        || !X509_gmtime_adj(X509_getm_notBefore(cert), -300)
        || !X509_gmtime_adj(X509_getm_notAfter(cert), 8 * 86400)
        || X509_NAME_add_entry_by_txt(
               name, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>(label.constData()), -1, -1, 0)
            != 1
        || X509_set_issuer_name(cert, root ? name : X509_get_subject_name(ca)) != 1
        || X509_set_pubkey(cert, key) != 1
        || !extend(cert, NID_basic_constraints, root ? "critical,CA:TRUE,pathlen:0" : "critical,CA:FALSE")
        || !extend(cert, NID_key_usage,
            root ? "critical,keyCertSign,cRLSign" : "critical,digitalSignature,keyEncipherment"))
        return false;
    if (!root
        && (!extend(cert, NID_subject_alt_name, "IP:" + host)
            || !extend(cert, NID_ext_key_usage, "serverAuth")))
        return false;
    return X509_sign(cert, signer, EVP_sha256()) > 0;
}

QSslCertificate qtCert(X509* cert)
{
    const int size = i2d_X509(cert, nullptr);
    if (size <= 0)
        return QSslCertificate();
    QByteArray encoded(size, Qt::Uninitialized);
    auto* data = reinterpret_cast<unsigned char*>(encoded.data());
    if (i2d_X509(cert, &data) != size)
        return QSslCertificate();
    return QSslCertificate(encoded, QSsl::Der);
}

std::optional<Identity> identity(const QList<QSslCertificate>& chain, const QSslKey& key)
{
    if (chain.isEmpty() || key.isNull() || chain.first().isNull())
        return {};
    auto config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_3);
    config.setLocalCertificateChain(chain);
    config.setPrivateKey(key);
    config.setPeerVerifyMode(QSslSocket::VerifyNone); // Players authenticate inside the verified TLS channel.
    return Identity{config, QSslCertificate(), chain.first().digest(QCryptographicHash::Sha256)};
}

bool hex(const QString& value, qsizetype size)
{
    return value.size() == size
        && QString::fromLatin1(QByteArray::fromHex(value.toLatin1()).toHex()) == value;
}
} // namespace

bool enableTls()
{
    if (QSslSocket::availableBackends().contains(u"openssl"_s) && QSslSocket::activeBackend() != u"openssl")
        QSslSocket::setActiveBackend(u"openssl"_s);
    return QSslSocket::supportsSsl() && QSslSocket::isProtocolSupported(QSsl::TlsV1_3);
}

bool privateAddress(const QHostAddress& a)
{
    if (a.protocol() != QAbstractSocket::IPv4Protocol)
        return false;
    const auto ip = a.toIPv4Address();
    return a.isLoopback() || (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8;
}

std::optional<Identity> generateIdentity(const QHostAddress& addr)
{
    if (!privateAddress(addr) || !enableTls())
        return {};
    Key caKey(EVP_RSA_gen(2048), EVP_PKEY_free), leafKey(EVP_RSA_gen(2048), EVP_PKEY_free);
    Cert ca(X509_new(), X509_free), leaf(X509_new(), X509_free);
    if (!caKey || !leafKey || !ca || !leaf || !issue(ca.get(), caKey.get(), nullptr, caKey.get(), {})
        || !issue(leaf.get(), leafKey.get(), ca.get(), caKey.get(), addr.toString().toLatin1()))
        return {};
    std::unique_ptr<BIO, decltype(&BIO_free)> buf(BIO_new(BIO_s_mem()), BIO_free);
    if (!buf
        || PEM_write_bio_PrivateKey(buf.get(), leafKey.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1)
        return {};
    char* pem = nullptr;
    const auto length = BIO_get_mem_data(buf.get(), &pem);
    if (length <= 0)
        return {};
    QSslKey key(QByteArray::fromRawData(pem, length), QSsl::Rsa, QSsl::Pem, QSsl::PrivateKey);
    OPENSSL_cleanse(pem, static_cast<size_t>(length));
    auto result = identity({qtCert(leaf.get())}, key);
    if (!result)
        return {};
    result->anchor = qtCert(ca.get());
    if (result->anchor.isNull())
        return {};
    return result;
}

std::optional<Identity> loadIdentity(const QByteArray& chain, const QByteArray& key)
{
    if (!enableTls())
        return {};
    auto tlsKey = QSslKey(key, QSsl::Rsa);
    if (tlsKey.isNull())
        tlsKey = QSslKey(key, QSsl::Ec);
    return identity(QSslCertificate::fromData(chain), tlsKey);
}

bool Endpoint::valid() const
{
    if (!port || host.size() > 253)
        return false;
    if (!anchor.isNull()) {
        const QHostAddress addr(host);
        return privateAddress(addr) && addr.toString() == host && pin.size() == 32;
    }
    static const QRegularExpression label(u"^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$"_s);
    if (!pin.isEmpty() || !host.contains(u'.') || !QHostAddress(host).isNull())
        return false;
    for (const auto& part : host.split(u'.'))
        if (!label.match(part).hasMatch())
            return false;
    return host.back().isLetter();
}

QUrl Endpoint::url() const
{
    QUrl address;
    address.setScheme(u"wss"_s);
    address.setHost(host);
    address.setPort(port);
    address.setPath(u"/cines/v1"_s);
    return address;
}

QSslConfiguration Endpoint::clientTls() const
{
    auto tls = QSslConfiguration::defaultConfiguration();
    tls.setProtocol(QSsl::TlsV1_3);
    tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
    if (!anchor.isNull())
        tls.setCaCertificates({anchor});
    return tls;
}

bool Endpoint::verified(const QSslConfiguration& tls) const
{
    const auto leaf = tls.peerCertificate();
    if (!valid() || tls.sessionProtocol() != QSsl::TlsV1_3 || leaf.isNull())
        return false;
    const auto sans = leaf.subjectAlternativeNames();
    if (anchor.isNull()) {
        for (const auto& name : sans.values(QSsl::DnsEntry))
            if (name.compare(host, Qt::CaseInsensitive) == 0)
                return true;
        return false;
    }
    return leaf.digest(QCryptographicHash::Sha256) == pin && sans.values(QSsl::IpAddressEntry).contains(host);
}

QString Invitation::card() const
{
    return QStringList{u"CINES1"_s, endpoint.host, QString::number(endpoint.port), room, invite,
        QString::fromLatin1(endpoint.anchor.toDer().toBase64(QByteArray::Base64UrlEncoding)),
        QString::fromLatin1(endpoint.pin.toHex())}
        .join(u'|');
}

std::optional<Invitation> Invitation::parse(const QString& card)
{
    if (card.size() > 8192)
        return {};
    const auto fields = card.split(u'|');
    if (fields.size() != 7 || fields[0] != u"CINES1" || !hex(fields[3], 32) || !hex(fields[4], 64))
        return {};
    Endpoint endpoint{fields[1], fields[2].toUShort(), QSslCertificate(), {}};
    if (!fields[5].isEmpty()) {
        endpoint.anchor
            = QSslCertificate(QByteArray::fromBase64(fields[5].toLatin1(),
                                  QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors),
                QSsl::Der);
        endpoint.pin = QByteArray::fromHex(fields[6].toLatin1());
        if (endpoint.anchor.isNull())
            return {};
    }
    Invitation out{endpoint, fields[3], fields[4]};
    if (!endpoint.valid() || out.card() != card)
        return {};
    return out;
}
} // namespace cines::net

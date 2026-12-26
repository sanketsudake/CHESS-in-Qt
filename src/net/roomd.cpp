#include "Server.hpp"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

using namespace Qt::StringLiterals;
namespace {
bool ownerOnly(const QFileInfo& file)
{
    using F = QFileDevice;
    return !file.isSymLink()
        && !(file.permissions()
            & (F::ReadGroup | F::WriteGroup | F::ExeGroup | F::ReadOther | F::WriteOther | F::ExeOther));
}

QByteArray readPem(const QString& path, bool secret)
{
    const QFileInfo info(path);
    QFile file(path);
    if (!info.isFile() || (secret && !ownerOnly(info)) || info.size() > 65536
        || !file.open(QIODevice::ReadOnly))
        return {};
    return file.read(65536);
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"cines-roomd"_s);
    QCommandLineParser parser;
    parser.setApplicationDescription(u"Experimental CINES private room server. Specify all five options."_s);
    parser.addHelpOption();
    parser.addOptions({{u"bind"_s, u"Listen only at this local IP address."_s, u"ip"_s},
        {u"port"_s, u"TLS port."_s, u"number"_s},
        {u"cert"_s, u"PEM certificate chain, leaf first."_s, u"file"_s},
        {u"key"_s, u"Owner-only PEM private key file."_s, u"file"_s},
        {u"database"_s, u"SQLite file in a private directory."_s, u"file"_s}});
    parser.process(app);
    const QHostAddress ip(parser.value(u"bind"_s));
    const auto port = parser.value(u"port"_s).toUShort();
    const QFileInfo file(parser.value(u"database"_s));
    if (!parser.positionalArguments().isEmpty() || ip.isNull() || !port || ip.isMulticast()
        || ip == QHostAddress::Any || ip == QHostAddress::AnyIPv4 || ip == QHostAddress::AnyIPv6
        || !file.isAbsolute() || file.isSymLink() || (file.exists() && !file.isFile())
        || !ownerOnly(QFileInfo(file.absolutePath())) || !file.dir().exists()) {
        qCritical("Specify a local interface, port and absolute database path in a private directory.");
        return 2;
    }
    const auto identity = cines::net::loadIdentity(
        readPem(parser.value(u"cert"_s), false), readPem(parser.value(u"key"_s), true));
    if (!identity) {
        qCritical("Check TLS support, certificate chain and owner-only key permissions.");
        return 2;
    }
    cines::net::Server server(file.absoluteFilePath());
    if (!server.start(ip, port, *identity)) {
        qCritical("Cannot recover room storage or start the listener.");
        return 1;
    }
    QTimer monitor;
    QObject::connect(&monitor, &QTimer::timeout, &app, [&server] {
        if (!server.healthy())
            QCoreApplication::exit(1);
    });
    monitor.start(1000);
    return app.exec();
}

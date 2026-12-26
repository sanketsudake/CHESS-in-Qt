#include "Client.hpp"
#include "Server.hpp"
#include <QProcess>
#include <QSaveFile>
#include <QSslKey>
#include <QTemporaryDir>
#include <QTest>
#include <gtest/gtest.h>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
// Exercise a separate writer. Only the test process owns this temporary key.
TEST(Hosted, RestartAfterCommittedMovePreservesHistoryAndAborts)
{
    QTemporaryDir tmp;
    ASSERT_TRUE(tmp.isValid());
    const QHostAddress ip(QHostAddress::LocalHost);
    const auto identity = generateIdentity(ip);
    ASSERT_TRUE(identity);
    const auto key = tmp.filePath(u"host.key"_s);
    const auto chain = tmp.filePath(u"chain.pem"_s);
    const auto path = tmp.filePath(u"server.db"_s);
    const auto write = [](const QString& fileName, const QByteArray& bytes) {
        QFile file(fileName);
        return file.open(QIODevice::NewOnly | QIODevice::WriteOnly,
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            && !bytes.isEmpty() && file.write(bytes) == bytes.size();
    };
    ASSERT_TRUE(write(key, identity->tls.privateKey().toPem()));
    ASSERT_TRUE(write(chain, identity->tls.localCertificate().toPem()));
    QTcpServer reserve;
    ASSERT_TRUE(reserve.listen(ip, 0));
    const auto port = reserve.serverPort();
    reserve.close();
    QProcess child;
    child.setProgram(QString::fromUtf8(CINES_ROOMD_PATH));
    child.setArguments({u"--bind"_s, ip.toString(), u"--port"_s, QString::number(port), u"--database"_s, path,
        u"--cert"_s, chain, u"--key"_s, key});
    const auto launch = [&] {
        child.start();
        if (!child.waitForStarted(3000))
            return false;
        return QTest::qWaitFor(
            [&] {
                QTcpSocket probe;
                probe.connectToHost(ip, port);
                return probe.waitForConnected(100);
            },
            4000);
    };
    ASSERT_TRUE(launch());
    const auto invite = randomHex(32);
    const Endpoint endpoint{ip.toString(), port, identity->anchor, identity->pin};
    Client creator, guest;
    creator.create(endpoint, invite, false, 60, 2);
    ASSERT_TRUE(QTest::qWaitFor([&] { return creator.connected(); }, 4000));
    guest.join({endpoint, creator.state().value(u"room").toString(), invite});
    const auto both = [&] {
        return creator.connected() && guest.connected() && creator.state() == guest.state()
            && !creator.pending() && !guest.pending();
    };
    ASSERT_TRUE(QTest::qWaitFor(both, 4000));
    ASSERT_TRUE(creator.submit(u"ready"_s));
    ASSERT_TRUE(guest.submit(u"ready"_s));
    ASSERT_TRUE(QTest::qWaitFor(both, 4000));
    ASSERT_TRUE(guest.submit(u"move"_s, u"d2d4"_s));
    ASSERT_TRUE(QTest::qWaitFor(both, 4000));
    ASSERT_EQ(creator.game().currentPly(), 1u);
    child.kill();
    ASSERT_TRUE(child.waitForFinished(4000));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !creator.connected() && !guest.connected(); }, 3000));
    ASSERT_TRUE(launch());
    ASSERT_TRUE(QTest::qWaitFor(both, 10000));
    EXPECT_EQ(guest.game().currentPly(), 1u);
    EXPECT_TRUE(creator.state().value(u"reason") == u"aborted"_s);
    EXPECT_TRUE(creator.state().value(u"result") == u"*"_s);
    EXPECT_TRUE(creator.finalPgn().contains("1. d4 *"));
    creator.leave();
    guest.leave();
    child.terminate();
    ASSERT_TRUE(child.waitForFinished(4000));
}

class Loopback : public testing::Test {
protected:
    QTemporaryDir dir;
    QHostAddress ip{QHostAddress::LocalHost};
    QString invite = randomHex(32);
    Server server{dir.filePath(u"test.db"_s)};
    Endpoint ep;
    Client host, guest;
    void SetUp() override
    {
        ASSERT_TRUE(dir.isValid());
        auto identity = generateIdentity(ip);
        ASSERT_TRUE(identity);
        ASSERT_TRUE(server.start(ip, 0, *identity, invite));
        ep = Endpoint{ip.toString(), server.serverPort(), identity->anchor, identity->pin};
        host.create(ep, invite, true, 0, 0);
        ASSERT_TRUE(QTest::qWaitFor([this] { return host.connected(); }, 5000));
    }
    Invitation card() const { return {ep, host.state().value(u"room").toString(), invite}; }
    bool together() const
    {
        return host.connected() && guest.connected() && !host.pending() && !guest.pending()
            && host.state() == guest.state();
    }
    void join()
    {
        const auto parsed = Invitation::parse(card().card());
        ASSERT_TRUE(parsed);
        guest.join(*parsed);
        ASSERT_TRUE(QTest::qWaitFor([this] { return together(); }, 5000));
    }
};

// The coordinator waits for *both* real clients to observe each transaction.
// Construct each line from an allowlist. Never serialize a wire frame here.
TEST_F(Loopback, RecordAgreedGame)
{
    EXPECT_TRUE(host.finalPgn().isEmpty());
    QByteArray trace;
    const auto record = [&](Message event, bool beforeStart = false) {
        const auto& state = host.state();
        const auto step = event.value(u"name").toString();
        const auto ready = state.value(u"ready").toArray();
        const auto phase = state.value(u"phase").toString();
        const bool started = phase == u"live" || phase == u"final";
        const bool assigned = !state.value(u"assignment").toString().isEmpty();
        QJsonArray line;
        const auto offers = state.value(u"offers").toArray();
        for (int i = 1; i <= state.value(u"moves").toArray().size(); ++i)
            line.append(offers.contains(i) ? u"offer"_s : u"move"_s);
        const bool agreed = state.value(u"reason") == u"accepted"_s;
        if (agreed)
            line.append(u"accept"_s);
        Message post{{u"ticket"_s, assigned ? u"used"_s : u"open"_s},
            {u"guest"_s, guest.seat() == u"guest" && assigned ? u"A"_s : u"none"_s},
            {u"phase"_s, beforeStart ? u"waiting"_s : (agreed ? u"agreed"_s : phase)}, {u"due"_s, false},
            {u"hostOnline"_s, host.connected()}, {u"guestOnline"_s, guest.connected()},
            {u"hostReady"_s, started || ready.contains(u"creator"_s)},
            {u"guestReady"_s, started || ready.contains(u"guest"_s)}, {u"hostGen"_s, 0}, {u"guestGen"_s, 0},
            {u"line"_s, line}, {u"seen"_s, step == u"Deliver" ? guest.state().value(u"rev").toInt() : 0}};
        event.insert(u"applied"_s, true);
        event.insert(u"post"_s, post);
        trace += encode(event) + '\n';
    };
    join();
    ASSERT_TRUE(together());
    ASSERT_EQ(host.state().value(u"serial").toInt(), 2);
    record({{u"name"_s, u"Claim"_s}, {u"actor"_s, u"A"_s}, {u"valid"_s, true}});
    for (auto* client : {&host, &guest}) {
        ASSERT_EQ(client->state().value(u"assignment"), host.state().value(u"assignment"));
        ASSERT_TRUE(client->submit(u"ready"_s));
        ASSERT_TRUE(QTest::qWaitFor([this] { return together(); }, 5000));
        ASSERT_EQ(host.state().value(u"serial").toInt(), client == &host ? 3 : 4);
        ASSERT_TRUE(host.state().value(u"phase") == (client == &host ? u"waiting"_s : u"live"_s));
        // The second confirmation and Start share one durable transaction.
        record({{u"name"_s, u"Confirm"_s}, {u"actor"_s, client == &host ? u"host"_s : u"A"_s},
                   {u"generation"_s, 0}, {u"matches"_s, true}},
            client == &guest);
    }
    record({{u"name"_s, u"Start"_s}});
    for (auto* client : {&host, &guest}) {
        const int base = client->state().value(u"rev").toInt();
        const bool play = client == &host;
        ASSERT_TRUE(play ? client->submit(u"move"_s, u"e2e4"_s, true) : client->submit(u"accept"_s));
        ASSERT_TRUE(QTest::qWaitFor([this] { return together(); }, 5000));
        ASSERT_EQ(host.state().value(u"serial").toInt(), 5 + base);
        ASSERT_EQ(host.state().value(u"rev").toInt(), 1 + base);
        record({{u"name"_s, u"Commit"_s}, {u"actor"_s, play ? u"host"_s : u"A"_s},
            {u"op"_s, play ? u"offer"_s : u"accept"_s}, {u"base"_s, base}, {u"room"_s, 1},
            {u"generation"_s, 0}});
    }
    ASSERT_TRUE(guest.state().value(u"reason") == u"accepted"_s);
    ASSERT_TRUE(guest.state().value(u"result") == u"1/2-1/2"_s);
    record({{u"name"_s, u"Deliver"_s}, {u"version"_s, guest.state().value(u"rev")}});
    const auto pgn = guest.finalPgn();
    ASSERT_TRUE(pgn.contains("1. e4 1/2-1/2"));
    EXPECT_FALSE(pgn.contains(invite.toLatin1()));
    EXPECT_FALSE(pgn.contains(ep.host.toLatin1()));
    EXPECT_FALSE(pgn.contains(card().room.toLatin1()));
    const auto path = qEnvironmentVariable("CINES_ROOM_TRACE");
    if (!path.isEmpty()) {
        QSaveFile file(path);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write(trace), trace.size());
        ASSERT_TRUE(file.commit());
    }
}

TEST_F(Loopback, RejectWrongPinBeforeRedeeming)
{
    EXPECT_FALSE(Invitation::parse(card().card() + u' '));
    auto wrong = card();
    wrong.endpoint.pin[0] ^= 1;
    Client stranger;
    bool failed = false;
    QObject::connect(&stranger, &Client::notice, [&failed] { failed = true; });
    stranger.join(wrong);
    ASSERT_TRUE(QTest::qWaitFor([&failed] { return failed; }, 5000));
    EXPECT_TRUE(host.state().value(u"assignment").toString().isEmpty());
    join();
    EXPECT_TRUE(guest.connected());
}

TEST_F(Loopback, OnlyOneClaimWinsAndStoppingHostAbortsLivePlay)
{
    Client rival;
    bool declined = false;
    QObject::connect(&guest, &Client::notice, [&declined] { declined = true; });
    QObject::connect(&rival, &Client::notice, [&declined] { declined = true; });
    guest.join(card());
    rival.join(card());
    ASSERT_TRUE(QTest::qWaitFor(
        [&] {
            return declined && guest.connected() != rival.connected()
                && !host.state().value(u"assignment").toString().isEmpty();
        },
        5000));
    auto& player = guest.connected() ? guest : rival;
    ASSERT_TRUE(host.submit(u"ready"_s));
    ASSERT_TRUE(player.submit(u"ready"_s));
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return player.state().value(u"phase") == u"live"_s && player.state() == host.state(); }, 5000));
    server.finishHosting();
    ASSERT_TRUE(QTest::qWaitFor([&] { return player.state().value(u"reason") == u"aborted"_s; }, 5000));
    EXPECT_TRUE(player.state().value(u"result") == u"*"_s);
    EXPECT_FALSE(server.isListening());
}
TEST_F(Loopback, ConcurrentConfirmReconnectAndRematch)
{
    join();
    ASSERT_TRUE(host.submit(u"ready"_s));
    ASSERT_TRUE(guest.submit(u"ready"_s));
    ASSERT_TRUE(
        QTest::qWaitFor([this] { return together() && host.state().value(u"phase") == u"live"_s; }, 5000));
    auto* previous = guest.findChild<QWebSocket*>();
    ASSERT_NE(previous, nullptr);
    previous->abort();
    ASSERT_TRUE(QTest::qWaitFor([this] { return !guest.connected(); }, 1000));
    ASSERT_TRUE(host.submit(u"move"_s, u"e2e4"_s));
    ASSERT_TRUE(QTest::qWaitFor([this] { return together(); }, 6000));
    ASSERT_TRUE(guest.submit(u"resign"_s));
    ASSERT_TRUE(
        QTest::qWaitFor([this] { return together() && host.state().value(u"result") == u"1-0"_s; }, 5000));
    ASSERT_TRUE(guest.submit(u"rematch"_s));
    ASSERT_TRUE(host.submit(u"rematch"_s));
    ASSERT_TRUE(
        QTest::qWaitFor([this] { return together() && host.state().value(u"white") == u"guest"_s; }, 5000));
    EXPECT_TRUE(host.state().value(u"phase") == u"waiting"_s);
    EXPECT_TRUE(host.state().value(u"ready").toArray().isEmpty());
}
} // namespace
} // namespace cines::net

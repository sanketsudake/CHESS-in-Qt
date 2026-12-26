#include "Room.hpp"
#include <QSaveFile>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
struct Authority : testing::Test {
    qint64 now = 100000;
    QString invite = randomHex(32), host = randomHex(32), guest = randomHex(32);
    QTemporaryDir tmp;
    QString file = tmp.filePath(u"rooms.db"_s);
    std::unique_ptr<Storage> db = std::make_unique<Storage>(file);
    Room room{*db, [this] { return now; }};

    void SetUp() override
    {
        ASSERT_TRUE(tmp.isValid() && db->healthy());
        auto cmd = request(u"create"_s);
        cmd.insert(u"invite"_s, invite);
        cmd.insert(u"nextSecret"_s, host);
        cmd.insert(u"white"_s, u"creator"_s);
        cmd.insert(u"initialMs"_s, 60000);
        cmd.insert(u"incrementMs"_s, 2000);
        ASSERT_TRUE(room.execute(1, cmd).value(u"type") == u"bound"_s);
    }
    Message claim() const
    {
        auto m = request(u"claim"_s);
        m.insert(u"room"_s, room.state().value(u"room"));
        m.insert(u"invite"_s, invite);
        m.insert(u"nextSecret"_s, guest);
        return m;
    }
    Message resume(const QString& old) const
    {
        auto m = request(u"resume"_s);
        m.insert(u"room"_s, room.state().value(u"room"));
        m.insert(u"secret"_s, old);
        m.insert(u"nextSecret"_s, randomHex(32));
        return m;
    }
    Message action(const QString& verb) const
    {
        auto m = request(verb);
        for (auto key : {u"room"_s, u"game"_s})
            m.insert(key, room.state().value(key));
        if (verb == u"ready")
            m.insert(u"assignment"_s, room.state().value(u"assignment"));
        else if (verb != u"cancel")
            m.insert(u"base"_s, room.state().value(u"rev"));
        return m;
    }
    Message move(const QString& uci, bool offer = false) const
    {
        auto m = action(u"move"_s);
        m.insert(u"offer"_s, offer);
        m.insert(u"uci"_s, uci);
        return m;
    }
    void start()
    {
        ASSERT_TRUE(room.execute(2, claim()).value(u"type") == u"bound"_s);
        for (Connection id : {1U, 2U}) {
            ASSERT_TRUE(room.execute(id, action(u"ready"_s)).value(u"type") == u"receipt"_s);
        }
        ASSERT_TRUE(room.state().value(u"phase") == u"live"_s);
    }
};
TEST_F(Authority, RejectsMalformedCommandsBeforeDispatch)
{
    const auto bytes = encode(claim());
    ASSERT_TRUE(decode(bytes, Direction::ToServer));
    for (const auto& bad :
        {QByteArray("{\"v\":1,") + bytes.mid(1), QByteArray("{\"extra\":{},") + bytes.mid(1),
            QByteArray(bytes).replace("\"v\":1", "\"v\":1e0"), bytes + QByteArray(1024, ' ')}) {
        EXPECT_FALSE(decode(bad, Direction::ToServer));
    }
    auto forged = claim();
    forged.insert(u"seat"_s, u"creator"_s);
    EXPECT_TRUE(room.execute(2, forged).value(u"type") == u"error"_s);
    EXPECT_FALSE(decode(encode(move(u"a9a1"_s)), Direction::ToServer));
    EXPECT_TRUE(room.seat(2).isEmpty());
}
TEST_F(Authority, SingleUseAndReplacementInvalidateOldConnection)
{
    auto cmd = claim();
    ASSERT_TRUE(room.execute(2, cmd).value(u"type") == u"bound"_s);
    EXPECT_TRUE(room.execute(3, cmd).value(u"type") == u"error"_s);
    cmd.insert(u"nextSecret"_s, randomHex(32));
    EXPECT_TRUE(room.execute(4, cmd).value(u"type") == u"error"_s);
    auto approval = action(u"ready"_s);
    ASSERT_TRUE(room.execute(2, approval).value(u"type") == u"receipt"_s);
    ASSERT_TRUE(room.execute(5, resume(guest)).value(u"type") == u"bound"_s);
    EXPECT_TRUE(room.execute(6, resume(guest)).value(u"type") == u"error"_s);
    room.detach(2);
    EXPECT_TRUE(room.seat(5) == u"guest");
    EXPECT_TRUE(room.execute(2, action(u"cancel"_s)).value(u"type") == u"error"_s);
    EXPECT_TRUE(room.execute(5, approval).value(u"type") == u"receipt"_s);
    EXPECT_TRUE(room.state().value(u"ready").toArray().isEmpty());
    room.execute(1, action(u"ready"_s));
    EXPECT_TRUE(room.state().value(u"phase") == u"waiting"_s);
    room.execute(5, action(u"ready"_s));
    EXPECT_TRUE(room.state().value(u"phase") == u"live"_s);
}
// Record the actual binding and the persisted lobby after every decision.
// Roles A and B and generations 0 and 1 exist only inside this fixture.
TEST_F(Authority, RecordCompetingClaimsAndDelayedClose)
{
    QByteArray trace;
    const auto observe = [&](Message event, bool applied) {
        const auto rows = db->load();
        ASSERT_EQ(rows.size(), 1);
        const auto state = rows.first().value(u"state").toObject();
        ASSERT_TRUE(state == room.state());
        const auto ready = state.value(u"ready").toArray();
        const bool assigned = !state.value(u"assignment").toString().isEmpty();
        const bool rotated = room.seat(4) == u"guest";
        const bool other = room.seat(3) == u"guest";
        Message post{{u"ticket"_s, rows.first().contains(u"invite") ? u"open"_s : u"used"_s},
            {u"guest"_s,
                other          ? u"B"_s
                    : assigned ? u"A"_s
                               : u"none"_s},
            {u"phase"_s, state.value(u"phase")}, {u"due"_s, false},
            {u"hostOnline"_s, room.seat(1) == u"creator"_s},
            {u"guestOnline"_s, rotated || other || room.seat(2) == u"guest"},
            {u"hostReady"_s, ready.contains(u"creator"_s)}, {u"guestReady"_s, ready.contains(u"guest"_s)},
            {u"hostGen"_s, 0}, {u"guestGen"_s, rotated ? 1 : 0}, {u"line"_s, QJsonArray{}}, {u"seen"_s, 0}};
        event.insert(u"applied"_s, applied);
        event.insert(u"post"_s, post);
        trace += encode(event) + '\n';
    };
    const auto submit
        = [&](Connection socket, const Message& cmd, const QString& name, const QString& actor) {
              Message event{{u"name"_s, name}, {u"actor"_s, actor}};
              if (name == u"Confirm") {
                  event.insert(u"generation"_s, socket == 4 ? 1 : 0);
                  event.insert(u"matches"_s, cmd.value(u"assignment") == room.state().value(u"assignment"));
              } else {
                  event.insert(u"valid"_s,
                      name == u"Claim" ? cmd.value(u"invite") == invite : cmd.value(u"secret") == guest);
              }
              const auto response = room.execute(socket, cmd);
              observe(event, response.value(u"type") != u"error"_s);
          };
    auto stale = action(u"ready"_s);
    stale.insert(u"assignment"_s, randomHex());
    submit(1, stale, u"Confirm"_s, u"host"_s);
    submit(2, claim(), u"Claim"_s, u"A"_s);
    auto second = claim();
    second.insert(u"nextSecret"_s, randomHex(32));
    submit(3, second, u"Claim"_s, u"B"_s);
    submit(2, action(u"ready"_s), u"Confirm"_s, u"A"_s);
    submit(4, resume(guest), u"Resume"_s, u"A"_s);
    submit(2, action(u"ready"_s), u"Confirm"_s, u"A"_s);
    const auto previous = room.seat(2);
    room.detach(2);
    observe({{u"name"_s, u"Detach"_s}, {u"actor"_s, u"A"_s}, {u"generation"_s, 0}},
        previous == u"guest" && room.seat(2).isEmpty());
    submit(4, action(u"ready"_s), u"Confirm"_s, u"A"_s);
    EXPECT_TRUE(room.seat(4) == u"guest");
    EXPECT_TRUE(room.seat(2).isEmpty() && room.seat(3).isEmpty());
    EXPECT_TRUE(room.state().value(u"ready").toArray() == QJsonArray{u"guest"_s});
    const auto path = qEnvironmentVariable("CINES_SEAT_TRACE");
    if (!path.isEmpty()) {
        QSaveFile file(path);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write(trace), trace.size());
        ASSERT_TRUE(file.commit());
    }
}
TEST_F(Authority, InvitationExpiresAtBoundary)
{
    now += 600000;
    EXPECT_TRUE(room.execute(2, claim()).value(u"type") == u"error"_s);
    EXPECT_TRUE(room.expired());
    EXPECT_FALSE(db->load().first().contains(u"creator"));
}
TEST_F(Authority, RetryIsIdempotentAndOffersExpire)
{
    start();
    const auto e4 = move(u"e2e4"_s, true);
    EXPECT_TRUE(room.execute(2, e4).value(u"type") == u"error"_s);
    EXPECT_TRUE(room.execute(1, move(u"e2e5"_s)).value(u"type") == u"error"_s);
    now += 1100;
    const auto receipt = room.execute(1, e4);
    ASSERT_TRUE(receipt.value(u"type") == u"receipt"_s);
    now += 1000;
    EXPECT_TRUE(receipt == room.execute(1, e4));
    auto changed = e4;
    changed.insert(u"offer"_s, false);
    EXPECT_TRUE(room.execute(1, changed).value(u"code") == u"conflict"_s);
    EXPECT_EQ(room.state().value(u"whiteMs").toInt(), 60900);
    room.execute(2, move(u"e7e5"_s));
    EXPECT_TRUE(room.execute(1, action(u"accept"_s)).value(u"type") == u"error"_s);
    room.execute(1, action(u"resign"_s));
    EXPECT_EQ(room.state().value(u"whiteMs").toInt(), 60900);
    EXPECT_TRUE(room.state().value(u"result") == u"0-1"_s);
}
TEST_F(Authority, MateEarnsIncrement)
{
    start();
    Connection id = 1;
    for (const auto& uci : {u"f2f3"_s, u"e7e5"_s, u"g2g4"_s, u"d8h4"_s}) {
        now += 500;
        ASSERT_TRUE(room.execute(id, move(uci)).value(u"type") == u"receipt"_s);
        id = 3 - id;
    }
    EXPECT_TRUE(room.state().value(u"reason") == u"mate"_s);
    EXPECT_EQ(room.state().value(u"blackMs").toInt(), 63000);
    chess::Game copy;
    EXPECT_TRUE(validateState(room.state(), copy));
}
TEST_F(Authority, DeadlineWinsEvenWhileDisconnected)
{
    start();
    room.detach(2);
    now += 60000;
    EXPECT_TRUE(room.execute(1, move(u"e2e4"_s)).value(u"type") == u"error"_s);
    EXPECT_TRUE(room.state().value(u"reason") == u"flag"_s);
    EXPECT_TRUE(room.state().value(u"moves").toArray().isEmpty());
    EXPECT_EQ(room.state().value(u"whiteMs").toInt(), 0);
}
TEST_F(Authority, RecoveryKeepsDecisionsAndAbortsUncertainClock)
{
    start();
    auto cmd = move(u"e2e4"_s);
    auto receipt = room.execute(1, cmd);
    db.reset();
    Storage disk(file);
    const auto rows = disk.load();
    ASSERT_EQ(rows.size(), 1);
    const auto bytes = encode(rows.first());
    for (const auto& value : {host, guest, invite}) {
        EXPECT_FALSE(bytes.contains(value.toLatin1()));
    }
    Room recovered(disk, [this] { return now; });
    ASSERT_TRUE(recovered.recover(rows.first()));
    EXPECT_TRUE(recovered.state().value(u"reason") == u"aborted"_s);
    EXPECT_TRUE(recovered.state().value(u"result") == u"*"_s);
    EXPECT_TRUE(recovered.seat(1).isEmpty());
    ASSERT_TRUE(recovered.execute(3, resume(host)).value(u"type") == u"bound"_s);
    EXPECT_TRUE(recovered.execute(3, cmd) == receipt);
    EXPECT_EQ(recovered.state().value(u"moves").toArray().size(), 1);
}
TEST_F(Authority, FailedDecisionWriteRollsBackStateAndDisablesWriter)
{
    start();
    auto committed = db->load().first();
    const auto unchanged = committed;
    committed.insert(u"changed"_s, now + 1);
    // Force a primary key conflict after the snapshot write, in the same transaction.
    const auto cmd = move(u"e2e4"_s);
    const auto decision = room.execute(1, cmd);
    ASSERT_TRUE(decision.value(u"type") == u"receipt"_s);
    const auto key = cmd.value(u"game").toString() + u"creator"_s + cmd.value(u"id").toString();
    const auto original = db->lookup(key);
    ASSERT_FALSE(original.isEmpty());
    const auto saved = db->load().first();
    ASSERT_FALSE(saved == unchanged);
    EXPECT_FALSE(db->save(committed, original));
    EXPECT_FALSE(db->healthy());
    db.reset();
    Storage disk(file);
    const auto recovered = disk.load();
    ASSERT_EQ(recovered.size(), 1);
    EXPECT_TRUE(recovered.first() == saved);
    EXPECT_TRUE(disk.lookup(key) == original);
}

TEST_F(Authority, MissingReceiptsStopRecovery)
{
    start();
    db.reset();
    const auto name = u"recovery-test"_s;
    {
        auto writer = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
        writer.setDatabaseName(file);
        ASSERT_TRUE(writer.open());
        QSqlQuery q(writer);
        ASSERT_TRUE(q.exec(u"DELETE FROM decisions"_s));
        writer.close();
    }
    QSqlDatabase::removeDatabase(name);
    Storage disk(file);
    EXPECT_TRUE(disk.load().isEmpty());
    EXPECT_FALSE(disk.healthy());
}

TEST_F(Authority, ReplicaRejectsUnexplainedClockChanges)
{
    start();
    Replica copy;
    ASSERT_EQ(copy.apply(room.state(), false), Replica::Change::Applied);
    room.execute(1, move(u"e2e4"_s));
    auto forged = room.state();
    forged.insert(u"blackMs"_s, 1);
    EXPECT_EQ(copy.apply(forged, false), Replica::Change::Invalid);
    forged = room.state();
    forged.insert(u"whiteMs"_s, 1000);
    EXPECT_EQ(copy.apply(forged, false), Replica::Change::Invalid);
}
TEST_F(Authority, ReplicaProtectsHistoryAndRematchBoundary)
{
    start();
    Replica copy;
    using Change = Replica::Change;
    const auto original = room.state();
    ASSERT_EQ(copy.apply(original, false), Change::Applied);
    room.execute(1, move(u"e2e4"_s, true));
    EXPECT_EQ(copy.apply(room.state(), false), Change::Applied);
    EXPECT_EQ(copy.apply(original, false), Change::Invalid);
    auto forged = room.state();
    forged.insert(u"serial"_s, 100);
    forged.insert(u"moves"_s, QJsonArray{u"d2d4"_s});
    EXPECT_EQ(copy.apply(forged, false), Change::Invalid);
    room.execute(2, action(u"accept"_s));
    ASSERT_EQ(copy.apply(room.state(), false), Change::Applied);
    auto rematch = action(u"rematch"_s);
    room.execute(1, rematch);
    room.execute(2, action(u"rematch"_s));
    EXPECT_EQ(copy.apply(room.state(), false), Change::Invalid);
    EXPECT_EQ(copy.apply(room.state(), true), Change::Applied);
    EXPECT_TRUE(room.execute(1, rematch).value(u"type") == u"error"_s);
}
} // namespace
} // namespace cines::net

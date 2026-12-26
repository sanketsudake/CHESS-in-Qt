#include "GameArchive.hpp"
#include "GameController.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <gtest/gtest.h>

namespace cines {
namespace {

using chess::Color;
using chess::Square;

TEST(GameClock, DebitAndIncrementBelongToTheMover)
{
    GameController game;
    MatchOptions config;
    config.seconds = 180;
    config.increment = 2;
    game.startMatch(config);
    game.selectSquare(Square::E2);
    ASSERT_TRUE(game.moveTo(Square::E4));
    const auto saved = game.snapshot();
    EXPECT_GT(saved.remaining[0], 180000);
    EXPECT_LE(saved.remaining[0], 182000);
    EXPECT_EQ(game.timeLeft(Color::Black), QStringLiteral("03:00"));
    game.undo();
    game.goToPly(0);
    EXPECT_EQ(game.currentPly(), 1U);
    GameController restored;
    restored.restore(saved);
    EXPECT_EQ(restored.fen(), game.fen());
    EXPECT_EQ(restored.snapshot().remaining[0], saved.remaining[0]);
}

TEST(GameClock, FlagFallStopsPlayAndSetsPgnResult)
{
    GameController game;
    SavedGame state;
    state.options.seconds = 60;
    state.remaining = {80, 60000};
    QSignalSpy end(&game, &GameController::gameOver);
    game.restore(state);
    ASSERT_TRUE(end.wait(2000));
    EXPECT_TRUE(game.isGameOver());
    EXPECT_EQ(game.outcome(), chess::Outcome::BlackWins);
    EXPECT_EQ(game.timeLeft(Color::White), QStringLiteral("00:00"));
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("[Result \"0-1\"]")));
    game.selectSquare(Square::E2);
    EXPECT_FALSE(game.moveTo(Square::E4));
    game.newGame();
    EXPECT_FALSE(game.isGameOver());
}

TEST(GameClock, SnapshotAtExpiryUsesTheClockBeforeTheNextTick)
{
    for (const bool bareKing : {false, true}) {
        GameController game;
        if (bareKing) {
            ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/8/8/8/8/8/8/R3K3 w - - 0 1")));
        }
        auto state = game.snapshot();
        state.options.seconds = 60;
        state.remaining = {30, 60000};
        game.restore(state);
        // Wait past the deadline without dispatching the timer callback.
        QTest::qSleep(45);
        ASSERT_FALSE(game.isGameOver());
        const auto atDeadline = game.snapshot();
        ASSERT_EQ(atDeadline.remaining[0], 0);
        EXPECT_EQ(atDeadline.outcome(), bareKing ? chess::Outcome::Draw : chess::Outcome::BlackWins);
        GameController resumed;
        resumed.restore(atDeadline);
        EXPECT_TRUE(resumed.isGameOver());
        EXPECT_EQ(atDeadline.result, resumed.statusText());
    }
}

TEST(GameClock, BareKingCannotWinOnTime)
{
    GameController game;
    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/8/8/8/8/8/8/R3K3 w - - 0 1")));
    auto state = game.snapshot();
    state.options.seconds = 60;
    state.remaining = {80, 60000};
    QSignalSpy end(&game, &GameController::gameOver);
    game.restore(state);
    ASSERT_TRUE(end.wait(2000));
    EXPECT_EQ(end.first().first().value<chess::Outcome>(), chess::Outcome::Draw);
    EXPECT_EQ(game.outcome(), chess::Outcome::Draw);
    EXPECT_TRUE(game.statusText().contains(QStringLiteral("draw")));
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("[Result \"1/2-1/2\"]")));
    EXPECT_EQ(game.snapshot().outcome(), chess::Outcome::Draw);
    GameController reopened;
    reopened.restore(game.snapshot());
    EXPECT_EQ(reopened.outcome(), chess::Outcome::Draw);
}

TEST(GameClock, ForcedCaptureEndsTheGameBeforeTheClockCanAwardAWin)
{
    GameController game;
    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("8/8/8/8/8/1K6/1R6/k7 w - - 12 52")));
    auto state = game.snapshot();
    state.options.seconds = 60;
    state.remaining = {60000, 60000};
    game.restore(state);
    game.selectSquare(Square::B2);
    ASSERT_TRUE(game.moveTo(Square::B1));
    EXPECT_EQ(game.outcome(), chess::Outcome::Draw);
    EXPECT_FALSE(game.liveTimed());
    EXPECT_EQ(game.snapshot().outcome(), chess::Outcome::Draw);
    EXPECT_TRUE(game.pgn().trimmed().endsWith(QStringLiteral("1/2-1/2")));
}

TEST(GameArchive, ResumeUsesOnlyTheLocalEnginePreference)
{
    QTemporaryDir temp;
    GameArchive archive(temp.filePath(QStringLiteral("games.json")));
    SavedGame game;
    game.options.computer = Color::Black;
    game.options.stockfish = QStringLiteral("/old/location/stockfish");
    ASSERT_TRUE(archive.save(game));
    auto entry = archive.entries().first();
    EXPECT_TRUE(entry.value(QStringLiteral("stockfish")).isBool());
    EXPECT_FALSE(QJsonDocument(entry).toJson().contains(game.options.stockfish.toUtf8()));
    entry.insert(QStringLiteral("enginePath"), QStringLiteral("/untrusted/stockfish"));

    // Decode only. The test binary is an executable in a nonstandard location.
    const auto local = QCoreApplication::applicationFilePath();
    const auto key = QStringLiteral("engine/stockfish");
    QSettings settings;
    settings.setValue(key, local);
    auto resumed = GameArchive::decode(entry);
    ASSERT_TRUE(resumed);
    EXPECT_EQ(resumed->options.stockfish, local);
    settings.setValue(key, temp.path());
    resumed = GameArchive::decode(entry);
    ASSERT_TRUE(resumed);
    EXPECT_EQ(resumed->options.stockfish, Engine::installedStockfish());
    settings.remove(key);
    entry.insert(QStringLiteral("stockfish"), local);
    resumed = GameArchive::decode(entry);
    ASSERT_TRUE(resumed);
    EXPECT_TRUE(resumed->options.stockfish.isEmpty());
}

TEST(GameArchive, RetainsLegacyMovesPastANewlyDetectedDraw)
{
    QTemporaryDir temp;
    GameArchive archive(temp.filePath(QStringLiteral("games.json")));
    GameController game;
    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/P7/8/8/8/8/8/3BK3 w - - 0 1")));
    ASSERT_TRUE(archive.save(game.snapshot()));
    auto entry = archive.entries().first();
    entry.insert(QStringLiteral("moves"), QJsonArray{QStringLiteral("a7a8b"), QStringLiteral("e8e7")});
    entry.insert(QStringLiteral("ply"), 2);
    const auto old = GameArchive::decode(entry);
    ASSERT_TRUE(old);
    game.restore(*old);
    EXPECT_EQ(game.currentPly(), 2U);
    EXPECT_EQ(game.outcome(), chess::Outcome::Draw);
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("1. a8=B Ke7 1/2-1/2")));
    ASSERT_TRUE(archive.save(game.snapshot()));
    ASSERT_TRUE(GameArchive::decode(archive.entries().first()));
    entry.insert(QStringLiteral("moves"), QJsonArray{QStringLiteral("a7a8b"), QStringLiteral("e8e5")});
    EXPECT_FALSE(GameArchive::decode(entry));
}

TEST(GameArchive, AtomicSaveRetainsMovesAndHistoryCursor)
{
    QTemporaryDir temp;
    GameArchive archive(temp.filePath(QStringLiteral("library/games.json")));
    GameController game;
    game.selectSquare(Square::E2);
    ASSERT_TRUE(game.moveTo(Square::E4));
    ASSERT_TRUE(archive.save(game.snapshot()));
    game.selectSquare(Square::C7);
    ASSERT_TRUE(game.moveTo(Square::C5));
    const auto end = game.fen();
    game.undo();
    ASSERT_TRUE(archive.save(game.snapshot()));
    ASSERT_EQ(archive.entries().size(), 1);
    auto record = archive.entries().first();
    auto saved = GameArchive::decode(record);
    ASSERT_TRUE(saved);
    GameController reopened;
    reopened.restore(*saved);
    EXPECT_EQ(reopened.fen(), game.fen());
    reopened.redo();
    EXPECT_EQ(reopened.fen(), end);
    record.insert(QStringLiteral("moves"), QJsonArray{QStringLiteral("e2e5")});
    EXPECT_FALSE(GameArchive::decode(record));
    game.newGame();
    ASSERT_TRUE(archive.save(game.snapshot()));
    EXPECT_EQ(archive.entries().size(), 2);
}
} // namespace
} // namespace cines

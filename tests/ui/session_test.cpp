#include "GameArchive.hpp"
#include "GameController.hpp"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>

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

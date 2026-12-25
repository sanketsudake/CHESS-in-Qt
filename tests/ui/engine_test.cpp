#include "Engine.hpp"
#include "GameController.hpp"

#include <QSignalSpy>
#include <gtest/gtest.h>

namespace cines {
namespace {
using chess::Color;
using chess::Square;

TEST(Computer, PlaysLegalReplyAndUndoesBothMoves)
{
    GameController controller;
    controller.startMatch({Color::Black, Level::Casual, {}});
    QSignalSpy spy(&controller, &GameController::moveMade);
    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    EXPECT_TRUE(controller.computerTurn());
    controller.selectSquare(Square::E7);
    EXPECT_EQ(controller.selectedSquare(), Square::None);
    ASSERT_TRUE(spy.wait(5000));
    ASSERT_EQ(controller.currentPly(), 2U);
    controller.undo();
    EXPECT_EQ(controller.currentPly(), 0U);
    controller.redo();
    EXPECT_EQ(controller.currentPly(), 2U);
    EXPECT_FALSE(controller.computerTurn());
}

TEST(Computer, ReplacingMatchCancelsSearch)
{
    GameController controller;
    controller.startMatch({Color::White, Level::Advanced, {}});
    controller.newGame();
    QSignalSpy spy(&controller, &GameController::moveMade);
    EXPECT_FALSE(spy.wait(150));
    EXPECT_EQ(controller.currentPly(), 0U);
}

TEST(Computer, InvalidEngineFallsBackToLocalPlay)
{
    GameController controller;
    QSignalSpy warning(&controller, &GameController::engineUnavailable);
    QSignalSpy moves(&controller, &GameController::moveMade);
    controller.startMatch({Color::White, Level::Beginner, QStringLiteral("/missing/cines-engine")});
    ASSERT_TRUE(moves.wait(5000));
    EXPECT_EQ(warning.count(), 1);
    EXPECT_EQ(controller.sideToMove(), Color::Black);
}

TEST(Computer, InstalledStockfishPlaysAsWhite)
{
    const auto path = qEnvironmentVariable("CINES_TEST_ENGINE");
    if (path.isEmpty())
        GTEST_SKIP() << "Set CINES_TEST_ENGINE to the Stockfish binary";
    GameController controller;
    QSignalSpy warning(&controller, &GameController::engineUnavailable);
    QSignalSpy moves(&controller, &GameController::moveMade);
    controller.startMatch({Color::White, Level::Intermediate, path});
    ASSERT_TRUE(moves.wait(9000));
    EXPECT_EQ(warning.count(), 0);
    EXPECT_EQ(controller.currentPly(), 1U);
    EXPECT_EQ(controller.sideToMove(), Color::Black);
}
} // namespace
} // namespace cines

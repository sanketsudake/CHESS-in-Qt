#include "Study.hpp"

#include "GameController.hpp"
#include "MoveListModel.hpp"

#include <QSignalSpy>
#include <gtest/gtest.h>

namespace cines {
namespace {
TEST(Study, ReadsAnnotatedMainLineAndPreservesNamesAndResult)
{
    QString error;
    const auto study = readPgn(QStringLiteral("[White \"Ada\"]\n[Result \"1-0\"]\n\n1.e4 {comment} e5 $1 "
                                              "(1... d5 (2. exd5)) 2.Nf3!? Nc6 ; main line\n3.Bb5 1-0"),
        error);
    ASSERT_TRUE(study) << error.toStdString();
    GameController controller;
    controller.restore(*study);
    EXPECT_EQ(controller.currentPly(), 0U);
    EXPECT_EQ(controller.history().size(), 5U);
    EXPECT_TRUE(controller.pgn().contains(QStringLiteral("[White \"Ada\"]")));
    EXPECT_TRUE(controller.pgn().contains(QStringLiteral("3. Bb5 1-0")));
    controller.goToPly(5);
    EXPECT_EQ(openingName(controller.game()), QStringLiteral("Ruy Lopez"));
    controller.goToPly(3);
    EXPECT_TRUE(openingName(controller.game()).isEmpty());
}

TEST(Study, BlackStartsInTheCorrectColumn)
{
    QString error;
    const auto study = readPgn(
        QStringLiteral("[SetUp \"1\"]\n[FEN \"4k3/8/8/8/8/8/8/R3K3 b Q - 5 30\"]\n30... Kd7 31. Ra7+ *"),
        error);
    ASSERT_TRUE(study) << error.toStdString();
    GameController controller;
    controller.restore(*study);
    MoveListModel model(controller);
    EXPECT_EQ(model.rowCount(), 2);
    EXPECT_EQ(model.plyAt(model.index(0, MoveListModel::WhiteColumn)), 0U);
    controller.redo();
    EXPECT_EQ(model.indexOfCurrentPly().column(), MoveListModel::BlackColumn);
    EXPECT_EQ(model.indexOfCurrentPly().data().toString(), QStringLiteral("Kd7"));
    EXPECT_EQ(model.plyAt(model.index(1, MoveListModel::WhiteColumn)), 2U);
}

TEST(Study, RejectsIllegalMovesAndAmbiguousFiles)
{
    for (const auto& text : {QStringLiteral("1. e5"), QStringLiteral("1.e4 (d4"),
             QStringLiteral("1. e4 * 1. d4 *"), QStringLiteral("[FEN \"bad\"]\n1.e4")}) {
        QString error;
        EXPECT_FALSE(readPgn(text, error));
        EXPECT_FALSE(error.isEmpty());
    }
}

TEST(Study, EmptyFinishedExportsRoundTripButBlankRecordsAreRejected)
{
    QString error;
    for (const auto& end : {QStringLiteral("1-0"), QStringLiteral("0-1"), QStringLiteral("1/2-1/2")}) {
        const auto record = readPgn(QStringLiteral("[Result \"%1\"]\n\n%1\n").arg(end), error);
        ASSERT_TRUE(record) << error.toStdString();
        GameController game;
        game.restore(*record);
        EXPECT_TRUE(game.history().empty());
        EXPECT_TRUE(game.pgn().trimmed().endsWith(end));
        EXPECT_TRUE(game.statusText().contains(end));
    }
    for (const auto& text : {QString(), QStringLiteral("*"), QStringLiteral("{annotation}"),
             QStringLiteral("[Result \"1-0\"]"), QStringLiteral("[Result \"1-0\"]\n*")}) {
        EXPECT_FALSE(readPgn(text, error));
    }
}

TEST(Study, ReviewPreservesAdjudicationAndNamesUntilTheFirstEdit)
{
    SavedGame state;
    state.options.seconds = 60;
    state.options.computer = chess::Color::White;
    state.remaining = {55000, 0};
    ASSERT_TRUE(state.game.playSan("e4"));
    GameController game;
    game.restore(state);
    const auto pgn = game.pgn();
    ASSERT_TRUE(pgn.contains(QStringLiteral("[White \"CINES\"]")));
    ASSERT_TRUE(pgn.contains(QStringLiteral("1. e4 1-0")));
    game.goToPly(0);
    EXPECT_EQ(game.pgn(), pgn);
    game.redo();
    EXPECT_EQ(game.pgn(), pgn);
    game.undo();
    game.selectSquare(chess::Square::E2);
    ASSERT_TRUE(game.moveTo(chess::Square::E4));
    EXPECT_EQ(game.pgn(), pgn);
    game.undo();
    game.selectSquare(chess::Square::D2);
    ASSERT_TRUE(game.moveTo(chess::Square::D4));
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("1. d4 *")));
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("[Result \"*\"]")));
}

TEST(Study, ReplayingTheSamePromotionKeepsTheLineUntilTheChoiceChanges)
{
    QString error;
    const auto study
        = readPgn(QStringLiteral("[FEN \"4k3/P7/8/8/8/8/8/4K3 w - - 0 1\"]\n\n1. a8=Q+ Ke7 1-0"), error);
    ASSERT_TRUE(study) << error.toStdString();
    GameController game;
    game.restore(*study);
    const auto pgn = game.pgn();
    game.selectSquare(chess::Square::A7);
    ASSERT_TRUE(game.moveTo(chess::Square::A8));
    game.finishPromotion(chess::PieceType::Queen);
    EXPECT_EQ(game.currentPly(), 1U);
    EXPECT_TRUE(game.canRedo());
    EXPECT_EQ(game.pgn(), pgn);
    game.undo();
    game.selectSquare(chess::Square::A7);
    ASSERT_TRUE(game.moveTo(chess::Square::A8));
    game.finishPromotion(chess::PieceType::Rook);
    EXPECT_FALSE(game.canRedo());
    EXPECT_TRUE(game.pgn().trimmed().endsWith(QStringLiteral("a8=R+ *")));
}

TEST(Study, CanReviewAnOlderContinuationAfterBishopUnderpromotion)
{
    const auto setup = QStringLiteral("[SetUp \"1\"]\n[FEN \"4k3/P7/8/8/8/8/8/3BK3 w - - 0 1\"]\n\n");
    QString error;
    const auto old = readPgn(setup + QStringLiteral("1. a8=B Ke7 *"), error);
    ASSERT_TRUE(old) << error.toStdString();
    GameController game;
    game.restore(*old);
    game.redo();
    EXPECT_TRUE(game.isGameOver());
    EXPECT_TRUE(game.canRedo());
    game.selectSquare(chess::Square::E8);
    EXPECT_FALSE(game.moveTo(chess::Square::E7));
    game.redo();
    EXPECT_EQ(game.currentPly(), 2U);
    EXPECT_EQ(game.outcome(), chess::Outcome::Draw);
    EXPECT_TRUE(game.pgn().contains(QStringLiteral("1. a8=B Ke7 1/2-1/2")));
    EXPECT_TRUE(readPgn(game.pgn(), error));

    EXPECT_FALSE(readPgn(setup + QStringLiteral("1. a8=B Ke5 *"), error));
    EXPECT_FALSE(readPgn(QStringLiteral("[FEN \"4k3/8/8/8/8/8/8/4K3 w - - 0 1\"]\n1. Ke2 *"), error));
    EXPECT_FALSE(readPgn(QStringLiteral("1. f3 e5 2. g4 Qh4# 3. Kf2 *"), error));
}

TEST(Study, HighlightsAMissedMate)
{
    chess::Game game;
    ASSERT_TRUE(game.playSan("f3"));
    ASSERT_TRUE(game.playSan("e5"));
    ASSERT_TRUE(game.playSan("g4"));
    Engine engine;
    MatchOptions options;
    options.level = Level::Advanced;
    const auto played = chess::Move::fromUci("b8c6");
    Suggestion found;
    QObject::connect(&engine, &Engine::ready, &engine, [&](const Suggestion& result) { found = result; });
    QSignalSpy done(&engine, &Engine::ready);
    engine.search(game, options, played);
    ASSERT_TRUE(done.wait(10000));
    EXPECT_EQ(found.move.toUci(), "d8h4");
    EXPECT_GT(found.loss, 300);
}
} // namespace
} // namespace cines

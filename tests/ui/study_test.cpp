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

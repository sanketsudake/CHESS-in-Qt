#include "Engine.hpp"
#include "GameAnalysis.hpp"
#include "GameController.hpp"
#include "MainWindow.hpp"
#include "Study.hpp"

#include <QAction>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <gtest/gtest.h>

namespace cines {
namespace {

TEST(Analysis, ReviewsTheWholeLineFromAnEarlierPlyAndFindsMate)
{
    chess::Game game;
    for (const auto* move : {"f3", "e5", "g4", "Qh4#"})
        ASSERT_TRUE(game.playSan(move));
    ASSERT_TRUE(game.goToPly(1));
    const auto original = game.fen();
    const auto rows = analyseGame(game).results();
    ASSERT_EQ(rows.size(), 4);
    EXPECT_EQ(rows[2].side, chess::Color::White);
    EXPECT_GE(rows[2].loss, 300);
    EXPECT_LT(rows[2].whiteScore, -29000);
    EXPECT_NE(rows[2].best, rows[2].played);
    EXPECT_EQ(rows[3].side, chess::Color::Black);
    EXPECT_EQ(rows[3].best, QStringLiteral("Qh4#"));
    EXPECT_EQ(rows[3].loss, 0);
    EXPECT_LT(rows[3].whiteScore, -29000);
    EXPECT_EQ(game.currentPly(), 1U);
    EXPECT_EQ(game.fen(), original);
    EXPECT_EQ(game.history().size(), 4U);
}

TEST(Analysis, BlackFirstAndUnderpromotionKeepTheirNotation)
{
    QString error;
    const auto study = readPgn(
        QStringLiteral("[SetUp \"1\"]\n[FEN \"4k3/8/8/8/8/8/1p6/4K3 b - - 0 34\"]\n34... b1=N *"), error);
    ASSERT_TRUE(study) << error.toStdString();
    const auto rows = analyseGame(study->game).results();
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].number, 34);
    EXPECT_EQ(rows[0].side, chess::Color::Black);
    EXPECT_EQ(rows[0].played, QStringLiteral("b1=N"));
    EXPECT_EQ(rows[0].whiteScore, 0);
    EXPECT_EQ(rows[0].alternative.promotion, chess::PieceType::Queen);
    EXPECT_GT(rows[0].loss, 300);
}

TEST(Analysis, ScoresRepetitionAsADrawEvenWithMaterialAdvantage)
{
    QString error;
    const auto study = readPgn(QStringLiteral("[SetUp \"1\"]\n[FEN \"4k3/8/8/8/8/8/8/R3K3 w - - 0 1\"]\n"
                                              "1. Ke2 Ke7 2. Ke1 Ke8 3. Ke2 Ke7 4. Ke1 Ke8 1/2-1/2"),
        error);
    ASSERT_TRUE(study) << error.toStdString();
    const auto rows = analyseGame(study->game).results();
    ASSERT_EQ(rows.size(), 8);
    EXPECT_GT(rows[0].whiteScore, 300);
    EXPECT_GT(rows[1].whiteScore, 300);
    EXPECT_EQ(rows.back().whiteScore, 0);
    EXPECT_EQ(rows.back().loss, 0);
}

TEST(Analysis, AccuracyIsPerMoveAndAnEmptySideHasNoScore)
{
    Accuracy accuracy;
    EXPECT_FALSE(accuracy.percent());
    accuracy.add(0);
    EXPECT_EQ(accuracy.percent(), 100);
    accuracy.add(300);
    EXPECT_EQ(accuracy.percent(), 68);
    accuracy.add(30000);
    EXPECT_EQ(accuracy.percent(), 46);
    EXPECT_TRUE(analyseGame(chess::Game{}).results().empty());
}

TEST(Analysis, TimedPlayNeverEnablesAssistance)
{
    MainWindow window;
    auto* game = window.findChild<GameController*>();
    ASSERT_NE(game, nullptr);
    auto* action = window.findChild<QAction*>(QStringLiteral("analyseGame"));
    ASSERT_NE(action, nullptr);
    EXPECT_FALSE(action->isEnabled());
    SavedGame saved;
    ASSERT_TRUE(saved.game.playSan("e4"));
    saved.options.seconds = 60;
    saved.remaining = {60000, 60000};
    game->restore(saved);
    EXPECT_FALSE(action->isEnabled());
    saved.options.seconds = 0;
    game->restore(saved);
    EXPECT_TRUE(action->isEnabled());
}

TEST(Analysis, ClosingImmediatelyDuringSearchLeavesTheNextReviewIndependent)
{
    chess::Game game;
    for (const auto* move : {"e4", "e5", "Nf3", "Nc6", "Bb5", "a6", "Ba4", "Nf6", "O-O", "Be7"})
        ASSERT_TRUE(game.playSan(move));
    QWidget parent;
    QTimer::singleShot(0, &parent, [&] {
        if (auto* dialog = parent.findChild<QDialog*>())
            dialog->reject();
    });
    showGameAnalysis(game, Theme::light(), false, &parent);
    EXPECT_EQ(parent.findChild<QDialog*>(), nullptr);
    chess::Game next;
    ASSERT_TRUE(next.playSan("d4"));
    const auto rows = analyseGame(next).results();
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows.front().played, QStringLiteral("d4"));
    EXPECT_EQ(game.currentPly(), 10U);
}

TEST(Analysis, GraphAndBestMovePreviewLeaveTheGameAlone)
{
    chess::Game game;
    for (const auto* move : {"f3", "e5", "g4", "Qh4#"})
        ASSERT_TRUE(game.playSan(move));
    const auto original = game.fen();
    QWidget parent;
    bool checked = false;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &parent, [&] {
        auto* dialog = parent.findChild<QDialog*>();
        if (!dialog)
            return;
        auto* table = dialog->findChild<QTableWidget*>();
        if (!table || table->rowCount() != 4)
            return;
        poll.stop();
        auto* graph = dialog->findChild<QWidget*>(QStringLiteral("evaluationGraph"));
        auto* next = dialog->findChild<QPushButton*>(QStringLiteral("nextBlunder"));
        auto* best = dialog->findChild<QPushButton*>(QStringLiteral("bestMove"));
        auto* message = dialog->findChild<QLabel*>(QStringLiteral("selectedMove"));
        if (next && graph && best && message) {
            next->click();
            EXPECT_EQ(table->currentRow(), 2);
            EXPECT_TRUE(message->text().contains(QStringLiteral("Blunder")));
            best->click();
            EXPECT_TRUE(best->isChecked());
            EXPECT_TRUE(message->text().contains(table->item(2, 2)->text()));
            QTest::mouseClick(graph, Qt::LeftButton, Qt::NoModifier, QPoint(graph->width() - 10, 10));
            EXPECT_EQ(table->currentRow(), 3);
            EXPECT_FALSE(best->isChecked());
            EXPECT_FALSE(best->isEnabled());
            checked = true;
        }
        dialog->reject();
    });
    QTimer::singleShot(15000, &parent, [&] {
        if (auto* dialog = parent.findChild<QDialog*>())
            dialog->reject();
    });
    poll.start(20);
    showGameAnalysis(game, Theme::dark(), true, &parent);
    EXPECT_TRUE(checked);
    EXPECT_EQ(game.fen(), original);
    EXPECT_EQ(game.currentPly(), 4U);
}

} // namespace
} // namespace cines

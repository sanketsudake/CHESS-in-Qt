#include "Study.hpp"

#include "GameController.hpp"
#include "MoveListModel.hpp"
#include "StudyDialogs.hpp"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QToolButton>

#include <QSignalSpy>
#include <QTemporaryDir>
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
    EXPECT_TRUE(controller.pgn().simplified().endsWith(QStringLiteral("3. Bb5 1-0")));
    controller.goToPly(5);
    EXPECT_EQ(openingName(controller.game()), QStringLiteral("Ruy Lopez"));
    controller.goToPly(3);
    EXPECT_EQ(openingName(controller.game()), QStringLiteral("King's Knight Opening"));
}

TEST(Study, KeepsNotesAndPlayableNestedLinesThroughArchiveAndExport)
{
    QString error;
    std::vector<StudyLine> lines;
    const auto study = readPgn(QStringLiteral("{Start} 1.e4! {centre (pawn)} e5 $1 (1...c5 2.Nf3 (2.Nc3)) "
                                              "(1...e6) 2.Nf3!? ; develops\nNc6 *"),
        error, &lines);
    ASSERT_TRUE(study) << error.toStdString();
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0].game.lastMove()->san, "Nf3");
    EXPECT_EQ(lines[1].game.lastMove()->san, "Nc3");
    EXPECT_EQ(lines[2].game.lastMove()->san, "e6");
    QTemporaryDir dir;
    GameArchive archive(dir.filePath(QStringLiteral("archive.json")));
    ASSERT_TRUE(archive.save(*study));
    const auto saved = GameArchive::decode(archive.entries().first());
    ASSERT_TRUE(saved);
    GameController controller;
    controller.restore(*saved);
    const auto exported = controller.pgn();
    for (const auto& part :
        {"{Start}", "e4!", "{centre (pawn)}", "$1", "(1... c5", "(2. Nc3)", "Nf3!?", "{ develops}"}) {
        EXPECT_TRUE(exported.contains(QString::fromLatin1(part))) << exported.toStdString();
    }
    const auto again = readPgn(exported, error, &lines);
    ASSERT_TRUE(again) << error.toStdString();
    EXPECT_EQ(again->headers.value(QStringLiteral("Annotations")),
        study->headers.value(QStringLiteral("Annotations")));
    controller.goToPly(1);
    controller.selectSquare(chess::Square::C7);
    ASSERT_TRUE(controller.moveTo(chess::Square::C5));
    EXPECT_TRUE(controller.pgn().contains(QStringLiteral("{centre (pawn)}")));
    EXPECT_FALSE(controller.pgn().contains(QStringLiteral("$1")));
    EXPECT_FALSE(controller.pgn().contains(QStringLiteral("develops")));
}

TEST(Study, RejectsMalformedOrIllegalSideLines)
{
    for (const auto& text :
        {"1.e4 e5 (1...e4)", "1.e4 ()", "(1.Nf3) 1.d4", "1.e4 {", "1.e4 )", "1.e4 e5 (1...c5 (1...Nd8))"}) {
        QString error;
        EXPECT_FALSE(readPgn(QString::fromLatin1(text), error)) << text;
        EXPECT_FALSE(error.isEmpty());
    }
}

TEST(Study, EntireOpeningBookReplays)
{
    ASSERT_EQ(openings().size(), 3865);
    for (const auto& row : openings()) {
        QString error;
        const auto study = readPgn(row.moves, error);
        ASSERT_TRUE(study) << row.moves.toStdString() << " " << error.toStdString();
        EXPECT_FALSE(study->game.history().empty());
    }
}

TEST(Study, InvalidEditsCannotReplaceTheMainLine)
{
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        ASSERT_NE(dialog, nullptr);
        QTimer::singleShot(1000, dialog, &QDialog::reject);
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        auto* editor = dialog->findChild<QPlainTextEdit*>();
        auto* check = dialog->findChild<QPushButton*>(QStringLiteral("validateStudy"));
        auto* choose = dialog->findChild<QComboBox*>(QStringLiteral("studyLine"));
        auto* slider = dialog->findChild<QSlider*>();
        ASSERT_TRUE(buttons && editor && check && choose && slider);
        QAbstractButton* apply = nullptr;
        for (auto* button : buttons->buttons())
            if (buttons->buttonRole(button) == QDialogButtonBox::AcceptRole)
                apply = button;
        ASSERT_NE(apply, nullptr);
        EXPECT_TRUE(apply->isEnabled());
        editor->setPlainText(QStringLiteral("1.e4 e5 (1...e4) *"));
        EXPECT_FALSE(apply->isEnabled());
        check->click();
        EXPECT_FALSE(apply->isEnabled());
        editor->setPlainText(QStringLiteral("1.e4 e5 (1...c5 2.Nf3 d6) *"));
        check->click();
        EXPECT_TRUE(apply->isEnabled());
        EXPECT_EQ(choose->count(), 2);
        choose->setCurrentIndex(1);
        EXPECT_EQ(slider->maximum(), 3);
        apply->click();
    });
    const auto saved = editStudy(nullptr, Theme::light(), QStringLiteral("1.d4 d5 *"), 1);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->game.history().size(), 2U);
    EXPECT_EQ(saved->game.currentPly(), 1U);
    EXPECT_EQ(saved->game.lastMove()->san, "e4");
}

TEST(Study, CannotStartFromAnEditorBoardWithoutAKing)
{
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        ASSERT_NE(dialog, nullptr);
        QTimer::singleShot(1000, dialog, &QDialog::reject);
        auto* tile = dialog->findChild<QToolButton*>(QStringLiteral("e1"));
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        ASSERT_TRUE(tile && buttons);
        tile->click();
        for (auto* button : buttons->buttons()) {
            if (buttons->buttonRole(button) == QDialogButtonBox::AcceptRole) {
                EXPECT_FALSE(button->isEnabled());
            }
        }
        dialog->reject();
    });
    EXPECT_FALSE(editPosition(nullptr, Theme::dark(), chess::Position::starting()));
}

TEST(Study, ExplorerSearchOpensAPlayableLine)
{
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        ASSERT_NE(dialog, nullptr);
        QTimer::singleShot(1000, dialog, &QDialog::reject);
        auto* search = dialog->findChild<QLineEdit*>();
        ASSERT_NE(search, nullptr);
        search->setText(QStringLiteral("Najdorf"));
        dialog->accept();
    });
    const auto line = exploreOpenings(nullptr, Theme::light(), chess::Game{});
    ASSERT_TRUE(line);
    EXPECT_TRUE(line->headers.value(QStringLiteral("Event")).toString().contains(QStringLiteral("Najdorf")));
    EXPECT_EQ(line->game.currentPly(), line->game.history().size());
    EXPECT_TRUE(line->game.canUndo());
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

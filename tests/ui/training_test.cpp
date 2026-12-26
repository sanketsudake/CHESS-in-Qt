#include "Training.hpp"

#include "BoardGeometry.hpp"
#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "GameController.hpp"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <gtest/gtest.h>

namespace cines {
namespace {

using chess::Square;

TEST(Training, DailyRotationCoversTheWholeCollection)
{
    QSet<int> seen;
    const QDate start(2026, 12, 22);
    for (int i = 0; i < exercises().size(); ++i)
        seen.insert(dailyExercise(start.addDays(i)));
    EXPECT_EQ(seen.size(), 1200);
    EXPECT_EQ(dailyExercise(start), dailyExercise(start.addDays(exercises().size())));
}

// Check all first moves, including quiet moves. A valid alternative should
// never be rejected as a wrong answer by a puzzle with one recorded line.
bool canMateInOne(const chess::Position& position)
{
    for (const auto move : chess::generateLegalMoves(position)) {
        const auto end = chess::applyMove(position, move);
        if (chess::isInCheck(end) && chess::generateLegalMoves(end).size() == 0)
            return true;
    }
    return false;
}

int countWinningStarts(const chess::Position& position)
{
    int count = 0;
    for (const auto move : chess::generateLegalMoves(position)) {
        const auto next = chess::applyMove(position, move);
        const auto replies = chess::generateLegalMoves(next);
        bool forced = replies.size() != 0;
        for (const auto reply : replies) {
            if (!canMateInOne(chess::applyMove(next, reply))) {
                forced = false;
                break;
            }
        }
        if (forced)
            ++count;
    }
    return count;
}

TEST(Training, OriginalExercisesStillForceMate)
{
    QSet<QString> positions;
    int shortMates = 0;
    for (const auto& exercise : exercises()) {
        if (exercise.rating)
            continue;
        SCOPED_TRACE(exercise.fen.constData());
        GameController game;
        const auto fen = QString::fromLatin1(exercise.fen);
        ASSERT_TRUE(game.setPositionFromFen(fen));
        positions.insert(fen);
        auto replay = game.game();
        const auto moves = QString::fromLatin1(exercise.solution).split(QChar(u' '));
        ASSERT_TRUE(moves.size() == 1 || moves.size() == 3);
        if (moves.size() == 1)
            ++shortMates;
        else {
            EXPECT_FALSE(canMateInOne(replay.position()));
            EXPECT_EQ(countWinningStarts(replay.position()), 1);
        }
        for (const auto& san : moves) {
            if (replay.currentPly() == 1) {
                EXPECT_EQ(replay.legalMoves().size(), 1U);
            }
            ASSERT_TRUE(replay.playSan(san.toStdString()));
            EXPECT_EQ(replay.lastMove()->san, san.toStdString());
        }
        EXPECT_EQ(replay.terminalReason(), chess::TerminalReason::Checkmate);
    }
    EXPECT_EQ(positions.size(), 30);
    EXPECT_EQ(shortMates, 15);
}

TEST(Training, ReplaysAllPositionsAndEveryThemeAtAllLevels)
{
    QSet<QString> positions;
    QSet<QString> groups;
    QStringList solved;
    EXPECT_EQ(practiceLevel(solved), 0);
    for (const auto& exercise : exercises()) {
        SCOPED_TRACE(exercise.fen.constData());
        GameController game;
        const auto fen = QString::fromLatin1(exercise.fen);
        ASSERT_TRUE(game.setPositionFromFen(fen));
        EXPECT_TRUE(positions.insert(fen) != positions.end());
        groups.insert(exercise.theme + QString::number(exercise.level()));
        const auto moves = exercise.solution.split(' ');
        ASSERT_EQ(moves.size() % 2, 1);
        auto replay = game.game();
        for (const auto& san : moves) {
            ASSERT_FALSE(replay.isOver());
            ASSERT_TRUE(replay.playSan(san.toStdString()));
            EXPECT_EQ(replay.lastMove()->san, san.toStdString());
        }
        if (exercise.theme.startsWith(QStringLiteral("Mate"))) {
            EXPECT_EQ(replay.terminalReason(), chess::TerminalReason::Checkmate);
        }
        if (solved.size() < 10 && exercise.level() == 0)
            solved << fen;
    }
    EXPECT_EQ(positions.size(), 1200);
    EXPECT_EQ(groups.size(), 30);
    EXPECT_EQ(practiceLevel(solved), 1);
    for (const auto& e : exercises())
        if (e.level() == 1)
            solved << QString::fromLatin1(e.fen);
    EXPECT_EQ(practiceLevel(solved), 2);
}

TEST(Training, StreakCountsDistinctLocalDatesAndKeepsTheBest)
{
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("practice.ini")), QSettings::IniFormat);
    const QDate start(2026, 12, 31);
    recordPractice(settings, start);
    recordPractice(settings, start);
    EXPECT_EQ(practiceStreak(settings, start), 1);
    recordPractice(settings, start.addDays(1));
    EXPECT_EQ(practiceStreak(settings, start.addDays(2)), 2);
    EXPECT_EQ(practiceStreak(settings, start.addDays(3)), 0);
    recordPractice(settings, start.addDays(3));
    EXPECT_EQ(practiceStreak(settings, start.addDays(3)), 1);
    EXPECT_EQ(settings.value(QStringLiteral("training/best")).toInt(), 2);
}

TEST(Training, RecordsResultsIncludingOldSavesButSkipsStudiesAndUnfinishedGames)
{
    QTemporaryDir temp;
    GameArchive archive(temp.filePath(QStringLiteral("games.json")));
    SavedGame state;
    state.options.seconds = 60;
    state.remaining = {0, 60000};
    state.options.computer = chess::Color::Black;
    GameController game;
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    auto legacy = archive.entries().first();
    legacy.remove(QStringLiteral("outcome"));

    game.newGame();
    ASSERT_TRUE(archive.save(game.snapshot()));
    state = SavedGame{};
    ASSERT_TRUE(state.game.playSan("f3"));
    ASSERT_TRUE(state.game.playSan("e5"));
    ASSERT_TRUE(state.game.playSan("g4"));
    ASSERT_TRUE(state.game.playSan("Qh4#"));
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    state.id = QUuid::createUuid();
    state.options.computer = chess::Color::White;
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    state.id = QUuid::createUuid();
    state.study = true;
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    state = SavedGame{};
    state.options.computer = chess::Color::Black;
    for (const auto* move : {"Nf3", "Nf6", "Ng1", "Ng8", "Nf3", "Nf6", "Ng1", "Ng8"}) {
        ASSERT_TRUE(state.game.playSan(move));
    }
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    auto records = archive.entries();
    records.last() = legacy;
    const auto record = statistics(records);
    EXPECT_EQ(record.wins, 1);
    EXPECT_EQ(record.losses, 1);
    EXPECT_EQ(record.draws, 1);
    EXPECT_EQ(record.localGames, 1);
}

TEST(Training, ExcludesPastedResultsAndCorrectsOldTimeoutWins)
{
    QTemporaryDir temp;
    GameArchive archive(temp.filePath(QStringLiteral("games.json")));
    GameController game;
    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/8/8/8/8/8/8/4K3 w - - 0 1")));
    ASSERT_TRUE(archive.save(game.snapshot()));
    EXPECT_EQ(statistics(archive.entries()).localGames, 0);

    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/8/8/8/8/8/8/R3K3 w - - 0 1")));
    auto state = game.snapshot();
    state.options.seconds = 60;
    state.options.computer = chess::Color::Black;
    state.remaining = {0, 60000};
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    auto old = archive.entries().first();
    old.insert(QStringLiteral("outcome"), static_cast<int>(chess::Outcome::BlackWins));
    EXPECT_EQ(GameArchive::recordedOutcome(old), chess::Outcome::Draw);
    EXPECT_EQ(statistics({old}).draws, 1);

    state = SavedGame{};
    state.options.seconds = 60;
    state.remaining = {0, 60000};
    game.restore(state);
    ASSERT_TRUE(archive.save(game.snapshot()));
    EXPECT_EQ(statistics(archive.entries()).localGames, 1);

    // Before the fix a save between expiry and the next tick had a
    // completed clock and outcome but no display text.
    auto expired = archive.entries().first();
    expired.insert(QStringLiteral("result"), QString{});
    EXPECT_EQ(statistics({expired}).localGames, 1);
    expired.insert(QStringLiteral("computer"), static_cast<int>(chess::Color::Black));
    EXPECT_EQ(statistics({expired}).losses, 1);
    expired.insert(QStringLiteral("white"), 100);
    EXPECT_EQ(statistics({expired}).losses, 0);
}

TEST(Training, BoardRetriesThenPlaysTheForcedReplyAndRecordsMate)
{
    const auto key = QStringLiteral("training/solved");
    bool finished = false;
    QTimer::singleShot(0, [&] {
        auto* dialog = QApplication::activeModalWidget();
        ASSERT_NE(dialog, nullptr);
        QTimer::singleShot(0, dialog, &QWidget::close);
        auto* choice = dialog->findChild<QComboBox*>(QStringLiteral("collection"));
        auto* view = dialog->findChild<BoardView*>();
        ASSERT_NE(choice, nullptr);
        ASSERT_NE(view, nullptr);
        choice->setCurrentIndex(22);
        const auto play = [&](Square square) {
            QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
                view->mapFromScene(geometry::squareCentre(square, true)));
        };
        play(Square::A7);
        play(Square::A6);
        play(Square::D8);
        play(Square::H4);
        play(Square::H4);
        play(Square::G3);
        EXPECT_EQ(
            QSettings().value(key).toStringList(), QStringList{QString::fromLatin1(exercises().at(22).fen)});
        for (const auto* label : dialog->findChildren<QLabel*>())
            if (label->text().startsWith(QStringLiteral("Checkmate!")))
                finished = true;
    });
    showTraining(nullptr, Theme::dark());
    EXPECT_TRUE(finished);
}
} // namespace
} // namespace cines

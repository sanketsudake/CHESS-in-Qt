#include "Training.hpp"

#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "GameController.hpp"
#include "PromotionDialog.hpp"
#include "chess/San.hpp"

#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace cines {

// Preserve the original order and FEN keys for players upgrading from v1.6.
static QList<Exercise> loadExercises()
{
    QList<Exercise> list{
        {"rnbqk1nr/pppp1ppp/3b4/4p3/P5P1/5P2/RPPPP2P/1NBQKBNR b Kkq g3 0 4", "Qh4#"},
        {"5k2/Q6r/pp3pp1/2n5/PB2P3/8/1P6/3R1K2 w - - 0 37", "Rd8#"},
        {"3r1b2/8/2Qpp2n/kp6/n7/B2Pp3/P1PNK1PP/R4B1R w - - 0 26", "Nb3#"},
        {"4k2r/1Np3pp/2r1bB2/Q4n1P/8/1n6/P3PPP1/RN2KB1R b KQk - 0 16", "Rc1#"},
        {"r1b1k3/p1np3R/2n5/bp1Q4/1p5p/4P2P/NBP5/4K1NR w Kq - 5 23", "Qg8#"},
        {"q2nknb1/2p4R/8/3R4/4p1N1/b5r1/3PBK2/R7 w - - 5 32", "Nf6#"},
        {"rnbqkbnr/ppppp2p/5p2/6p1/8/4P3/PPPPBPPP/RNBQK1NR w KQkq - 0 3", "Bh5#"},
        {"1rb2b2/npp1p3/3q3p/p1Pp1p1p/P5k1/1P1P2PN/1R2PP1P/1N2KB1R w K - 4 17", "f3#"},
        {"r2k3r/4b1n1/P1Qp1ppp/1B6/5P1P/7R/1P4P1/4K1N1 w - - 7 21", "Qd7#"},
        {"1rb2bnr/pppk4/3pp2P/5p2/8/N1P3P1/nB1PP2q/1R1QKBN1 b - - 0 15", "Qxg3#"},
        {"r2q1bn1/4pkp1/1p1pn3/2P5/p5Qr/N3P3/P1PP1P2/R1B1K1R1 w Q - 0 17", "Qg6#"},
        {"5b2/5p2/1pbk1B1p/3P4/P7/7P/3NB3/2Q1K3 w - - 1 32", "Qxc6#"},
        {"r1nqkbr1/1b1n2R1/2p5/p2p1P2/2P5/1N1P4/PP3P2/R2Q1KN1 w q - 2 16", "Qh5#"},
        {"1n6/3brk2/2p5/Pp6/2NP2p1/2PK2P1/P2R4/6N1 b - - 0 37", "Bf5#"},
        {"1r2k2q/p3pp2/2n5/2N5/PP1QP1b1/1P3P1P/8/RNb1KB1R w KQ - 0 22", "Qxh8#"},
        {"1n2kb2/rpq1p3/4pnp1/Pp1p2p1/1R1P4/6P1/P1P1P3/2BQKB2 b - - 2 20", "Qxg3+ Kd2 Ne4#"},
        {"1nb2bn1/r2p1p1r/2pk2pp/B3pPP1/P2PP3/1P5B/Q2KN2P/RN5R w - - 1 20", "Qa3+ c5 Qxc5#"},
        {"1N2k3/pp2bp2/7q/3p4/1p1P4/1R5N/P1P1P2r/3K4 b - - 0 25", "Rh1+ Ng1 Rxg1#"},
        {"r7/1r1b4/kp3p2/8/1KP5/6Q1/PPN1B2P/4R3 w - - 12 43", "Qa3+ Ba4 Qxa4#"},
        {"2r4Q/2p4p/1pn4k/1N4p1/PpP5/7K/3P3P/1RB2R2 w - - 3 31", "Rf6+ Kh5 Qxh7#"},
        {"rbb1k1nQ/2qp1pp1/4p3/4P3/5Q2/3P1P2/1PP4r/1NB1KBNR w K - 3 17", "Qxg8+ Ke7 Qfxf7#"},
        {"1nb2k2/1p3p2/r7/p1p2p2/P5P1/1PPq3r/3PQK1b/R1B5 b - - 1 29", "Qg3+ Kf1 Qg1#"},
        {"rnbqkbnr/pppp1ppp/8/4p3/5P2/7P/PPPPP1P1/RNBQKBNR b KQkq - 0 2", "Qh4+ g3 Qxg3#"},
        {"rnb1k1r1/3ppp1p/1qp2b2/pp6/P4P2/NP5P/3PB3/R1BQK2R b KQq - 0 15", "Bh4+ Kf1 Qf2#"},
        {"1n1k1b1r/2p1p1B1/3pp1p1/pq1P2P1/R4P2/7P/1P1R4/4n2K b - - 2 30", "Qf1+ Kh2 Rxh3#"},
        {"B1bk4/p2n2p1/1p6/P1B4p/4Q1p1/2p3K1/5r2/6NR w - - 2 30", "Qe7+ Kc7 Bd6#"},
        {"3k3r/B3b3/4pn2/8/1pb2p2/6P1/2P2P2/3K4 b - - 3 32", "Rh1+ Kd2 Ne4#"},
        {"rn2qbnr/p1p5/4p1R1/3p1k2/1P6/PP2P3/R2P1P2/1NBQ1K2 w - - 3 18", "Qg4+ Ke5 Qf4#"},
        {"2r1bb2/p3k3/N5p1/4p3/2R2P2/1q6/4N2P/1nK4R b - - 3 28", "Rxc4+ Nc3 Rxc3#"},
        {"6nr/p7/1R1b1p2/4pP1p/2k1P1pP/2P3P1/2KPR3/1NB3N1 w - - 2 33", "d3+ Kc5 Be3#"},
    };
    for (auto& puzzle : list)
        puzzle.theme
            = puzzle.solution.contains(' ') ? QStringLiteral("Mate in 2") : QStringLiteral("Mate in 1");
    QFile input(QStringLiteral(":/practice/tactics.tsv"));
    if (input.open(QIODevice::ReadOnly)) {
        while (!input.atEnd()) {
            const auto fields = input.readLine().trimmed().split('\t');
            if (fields.size() == 5)
                list.append(
                    Exercise{fields[3], fields[4], fields[0].toInt(), QString::fromLatin1(fields[1])});
        }
    }
    return list;
}

const QList<Exercise>& exercises()
{
    static const auto list = loadExercises();
    return list;
}

int dailyExercise(QDate day)
{
    // The library is sorted by rating. A stride coprime to 1,200 (and
    // the original 30) mixes levels without repeating a puzzle early.
    return static_cast<int>((day.toJulianDay() * 397) % exercises().size());
}

int practiceStreak(const QSettings& settings, QDate today)
{
    const auto last = settings.value(QStringLiteral("training/lastDay")).toDate();
    return last.isValid() && last.daysTo(today) >= 0 && last.daysTo(today) <= 1
        ? settings.value(QStringLiteral("training/streak")).toInt()
        : 0;
}

void recordPractice(QSettings& settings, QDate day)
{
    const auto key = QStringLiteral("training/lastDay");
    if (settings.value(key).toDate() == day)
        return;
    const int streak = practiceStreak(settings, day) + 1;
    settings.setValue(key, day);
    settings.setValue(QStringLiteral("training/streak"), streak);
    settings.setValue(QStringLiteral("training/best"),
        qMax(streak, settings.value(QStringLiteral("training/best")).toInt()));
}

int practiceLevel(const QStringList& solved)
{
    int counts[2] = {};
    for (const auto& puzzle : exercises()) {
        if (puzzle.level() < 2 && solved.contains(QString::fromLatin1(puzzle.fen)))
            ++counts[puzzle.level()];
    }
    return counts[0] < 10 ? 0 : counts[1] < 10 ? 1 : 2;
}

Record statistics(const QList<QJsonObject>& games)
{
    Record record;
    for (const auto& entry : games) {
        if (entry.value(QStringLiteral("study")).toBool()
            || (entry.value(QStringLiteral("result")).toString().isEmpty()
                && !GameArchive::clockExpired(entry)))
            continue;
        // A pasted terminal position has no played moves. A timed game
        // can legitimately end before White moves.
        const bool timed = entry.value(QStringLiteral("seconds")).toInt() > 0;
        if (!timed && entry.value(QStringLiteral("finish")).toString().isEmpty()
            && entry.value(QStringLiteral("moves")).toArray().isEmpty())
            continue;
        const auto outcome = GameArchive::recordedOutcome(entry);
        if (outcome == chess::Outcome::Ongoing)
            continue;
        const int side = entry.value(QStringLiteral("computer")).toInt(-1);
        if (side < 0) {
            ++record.localGames;
            continue;
        }
        if (outcome == chess::Outcome::Draw)
            ++record.draws;
        else if (outcome == chess::Outcome::WhiteWins || outcome == chess::Outcome::BlackWins) {
            const bool computerWon
                = (side == static_cast<int>(chess::Color::White)) == (outcome == chess::Outcome::WhiteWins);
            if (computerWon)
                ++record.losses;
            else
                ++record.wins;
        }
    }
    return record;
}

namespace {

const auto kSolved = QStringLiteral("training/solved");

class Practice : public QDialog {
public:
    Practice(QWidget* parent, const Theme& theme)
        : QDialog(parent)
        , scene_(game_)
    {
        setWindowTitle(tr("Tactics"));
        resize(610, 740);
        scene_.setTheme(theme);
        scene_.setAnimationEnabled(false);
        auto* layout = new QVBoxLayout(this);
        view_ = new BoardView(game_, scene_, this);
        new QShortcut(QKeySequence(Qt::Key_F6), this, view_, &BoardView::focusBoard);
        view_->setToolTip(tr("Press F6 for keyboard play."));
        auto* top = new QHBoxLayout;
        auto* today = new QPushButton(tr("Today"), this);
        collection_.setObjectName(QStringLiteral("collection"));
        collection_.setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        collection_.setMinimumContentsLength(23);
        top->addWidget(&collection_, 1);
        top->addWidget(today);
        layout->addLayout(top);
        auto* filters = new QHBoxLayout;
        levels_.addItems({tr("All levels"), tr("Beginner"), tr("Intermediate"), tr("Advanced")});
        themes_.addItem(tr("All themes"));
        for (const auto& puzzle : exercises())
            if (themes_.findText(puzzle.theme) < 0)
                themes_.addItem(puzzle.theme);
        filters->addWidget(&levels_, 1);
        filters->addWidget(&themes_, 1);
        auto* guided = new QPushButton(tr("Practise my level"), this);
        guided->setToolTip(tr("Solve ten puzzles at each level to progress. You can also choose any level."));
        filters->addWidget(guided);
        layout->addLayout(filters);
        layout->addWidget(view_, 1);
        layout->addWidget(&prompt_);
        prompt_.setAlignment(Qt::AlignCenter);
        auto* row = new QHBoxLayout;
        auto* reset = new QPushButton(tr("Retry"), this);
        auto* next = new QPushButton(tr("Next"), this);
        auto* clue = new QPushButton(tr("Hint"), this);
        row->addWidget(reset);
        row->addWidget(clue);
        row->addStretch();
        row->addWidget(&progress_);
        row->addWidget(next);
        layout->addLayout(row);

        connect(&game_, &GameController::positionChanged, &scene_, &BoardScene::rebuildPieces);
        connect(&game_, &GameController::selectionChanged, &scene_, &BoardScene::updateSelection);
        connect(&game_, &GameController::promotionRequested, this,
            [this](chess::Square, chess::Square, chess::Color side) {
                PromotionDialog dialog(side, scene_.renderer(), this);
                dialog.exec();
                game_.finishPromotion(dialog.chosenPiece());
            });
        connect(&game_, &GameController::positionChanged, this, &Practice::check);
        connect(
            today, &QPushButton::clicked, this, [this] { filter(0, dailyExercise(QDate::currentDate())); });
        connect(guided, &QPushButton::clicked, this,
            [this] { filter(practiceLevel(QSettings().value(kSolved).toStringList()) + 1, -1); });
        connect(next, &QPushButton::clicked, this, [this] {
            if (collection_.count())
                selectUnsolved((collection_.currentIndex() + 1) % collection_.count());
        });
        connect(reset, &QPushButton::clicked, this, &Practice::load);
        connect(clue, &QPushButton::clicked, this, [this] {
            const auto ply = static_cast<qsizetype>(game_.currentPly());
            if (ply < line_.size() && !solved_)
                prompt_.setText(tr("Try %1").arg(line_.at(ply)));
        });
        connect(&collection_, &QComboBox::currentIndexChanged, this, &Practice::load);
        for (auto* box : {&levels_, &themes_})
            connect(box, &QComboBox::currentIndexChanged, this, [this] { populate(-1); });
        filter(0, dailyExercise(QDate::currentDate()));
    }

private:
    void filter(int level, int desired)
    {
        const QSignalBlocker first(levels_);
        const QSignalBlocker second(themes_);
        levels_.setCurrentIndex(level);
        themes_.setCurrentIndex(0);
        populate(desired);
    }

    void populate(int desired)
    {
        const QSignalBlocker block(collection_);
        collection_.clear();
        for (int i = 0; i < exercises().size(); ++i) {
            const auto& puzzle = exercises().at(i);
            if ((levels_.currentIndex() && puzzle.level() + 1 != levels_.currentIndex())
                || (themes_.currentIndex() && puzzle.theme != themes_.currentText()))
                continue;
            collection_.addItem(
                tr("%1   ·   %2   ·   %3").arg(i + 1).arg(puzzle.theme, levels_.itemText(puzzle.level() + 1)),
                i);
        }
        if (desired >= 0) {
            collection_.setCurrentIndex(collection_.findData(desired));
            load();
        } else {
            selectUnsolved(0);
        }
    }

    void selectUnsolved(int start)
    {
        const auto solved = QSettings().value(kSolved).toStringList();
        const int count = collection_.count();
        int chosen = start;
        for (int n = 0; n < count; ++n) {
            const int index = (start + n) % count;
            if (!solved.contains(
                    QString::fromLatin1(exercises().at(collection_.itemData(index).toInt()).fen))) {
                chosen = index;
                break;
            }
        }
        const QSignalBlocker block(collection_);
        collection_.setCurrentIndex(chosen);
        load();
    }

    const Exercise& current() const { return exercises().at(collection_.currentData().toInt()); }

    void load()
    {
        if (collection_.currentIndex() < 0)
            return;
        const auto& exercise = current();
        solved_ = false;
        view_->setAttribute(Qt::WA_TransparentForMouseEvents, false);
        view_->clearMarks();
        line_ = QString::fromLatin1(exercise.solution).split(QChar(u' '));
        game_.setPositionFromFen(QString::fromLatin1(exercise.fen));
        scene_.setFlipped(game_.sideToMove() == chess::Color::Black);
        prompt_.setText(tr("%1   ·   %2   ·   Moves to find  %3")
                .arg(game_.statusText(), exercise.theme)
                .arg((line_.size() + 1) / 2));
        updateProgress();
    }

    void updateProgress()
    {
        const QSettings settings;
        progress_.setText(tr("%1 / %2 solved   ·   Streak  %3 d")
                .arg(settings.value(kSolved).toStringList().size())
                .arg(exercises().size())
                .arg(practiceStreak(settings, QDate::currentDate())));
    }

    void check()
    {
        const auto ply = static_cast<qsizetype>(game_.currentPly());
        if (ply % 2 == 0 || solved_)
            return;
        const bool mate = game_.game().terminalReason() == chess::TerminalReason::Checkmate;
        if (!mate && QString::fromStdString(game_.lastMove()->san) != line_.at(ply - 1)) {
            game_.undo();
            prompt_.setText(tr("Try again. Look for a different move."));
            return;
        }
        if (!mate && ply < line_.size()) {
            auto reply = game_.snapshot();
            if (reply.game.playSan(line_.at(ply).toStdString())) {
                game_.restore(reply);
                prompt_.setText(tr("Reply  %1   ·   Find your next move.").arg(line_.at(ply)));
            }
            return;
        }

        solved_ = true;
        view_->setAttribute(Qt::WA_TransparentForMouseEvents);
        const auto key = QString::fromLatin1(current().fen);
        QSettings settings;
        auto solved = settings.value(kSolved).toStringList();
        if (!solved.contains(key)) {
            solved.append(key);
            settings.setValue(kSolved, solved);
        }
        recordPractice(settings, QDate::currentDate());
        updateProgress();
        QStringList played;
        for (const auto& move : game_.history())
            played.append(QString::fromStdString(move.san));
        prompt_.setText((mate ? tr("Checkmate!   %1") : tr("Solved!   %1")).arg(played.join(QChar(u' '))));
    }

    BoardView* view_;
    QComboBox levels_;
    QComboBox themes_;
    bool solved_ = false;
    GameController game_;
    BoardScene scene_;
    QComboBox collection_;
    QLabel prompt_;
    QLabel progress_;
    QStringList line_;
};
} // namespace

void showTraining(QWidget* parent, const Theme& theme)
{
    Practice dialog(parent, theme);
    dialog.exec();
}

void showStatistics(QWidget* parent, const GameArchive& archive)
{
    const auto record = statistics(archive.entries());
    QMessageBox::information(parent, QObject::tr("Your statistics"),
        QObject::tr("Against the computer\n%1 wins   ·   %2 losses   ·   %3 draws\n\nLocal games completed   "
                    "%4\nPuzzles solved   %5 / %6\nStreak   %7 days   ·   Best   %8 days\n\nGame totals "
                    "cover your 50 most recent saves.")
            .arg(record.wins)
            .arg(record.losses)
            .arg(record.draws)
            .arg(record.localGames)
            .arg(QSettings().value(kSolved).toStringList().size())
            .arg(exercises().size())
            .arg(practiceStreak(QSettings(), QDate::currentDate()))
            .arg(QSettings().value(QStringLiteral("training/best")).toInt()));
}
} // namespace cines

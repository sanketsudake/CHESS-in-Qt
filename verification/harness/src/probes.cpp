#include "BoardGeometry.hpp"
#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "CapturedTray.hpp"
#include "GameController.hpp"
#include "MainWindow.hpp"
#include "PieceRenderer.hpp"
#include "Training.hpp"
#include "chess/San.hpp"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTest>
#include <QTimer>

#include <cstdio>

using namespace cines;
using chess::Square;

void trigger(MainWindow& window, const QString& name);

namespace {
void move(GameController& game, const char* san)
{
    const auto parsed = chess::san::parse(game.position(), san);
    if (!parsed)
        qFatal("Illegal SAN: %s", san);
    game.selectSquare(parsed->from);
    if (!game.moveTo(parsed->to))
        qFatal("Rejected move: %s", san);
}

void flag()
{
    GameController game;
    MatchOptions opt;
    opt.seconds = qEnvironmentVariableIsSet("CINES_FULL_MINUTE") ? 60 : 3;
    game.startMatch(opt);
    for (const auto* san : {"h3", "g5", "a4", "b5", "axb5", "Bb7", "Rxa7", "Bxg2", "Rxa8", "Bxh3", "Rxb8",
             "Bxf1", "Rxh7", "Bxe2", "Rxh8", "Bxb5", "Rxb5", "g4", "Qxg4", "e5", "Qxd7+", "Kxd7", "Rxg8",
             "Qh4", "Rxf8", "Qxf2+", "Kxf2", "Kd6", "Rxf7", "Kc6", "Rxe5", "Kb6", "Rxc7", "Kxc7"}) {
        move(game, san);
    }
    QSignalSpy end(&game, &GameController::gameOver);
    if (!end.wait((opt.seconds + 2) * 1000))
        qFatal("Clock did not expire");
    std::printf("ply=%zu fen=%s result=%s\n", game.currentPly(), qPrintable(game.fen()),
        qPrintable(game.pgn().trimmed().section(QChar(u' '), -1)));
}

void material()
{
    GameController game;
    if (!game.setPositionFromFen(QStringLiteral("4k3/P7/8/8/8/8/8/3BK3 w - - 0 1")))
        qFatal("Bad promotion setup");
    move(game, "a8=B");
    game.finishPromotion(chess::PieceType::Bishop);
    std::printf("ply=%zu fen=%s gameOver=%d\n", game.currentPly(), qPrintable(game.fen()), game.isGameOver());
}

void captures()
{
    GameController game;
    PieceRenderer renderer;
    CapturedTray black(game, renderer, chess::Color::Black);
    black.resize(260, 58);
    const auto icon = [&] {
        black.refresh();
        return black.grab(QRect(0, 38, 20, 20)).toImage();
    };
    if (!game.setPositionFromFen(QStringLiteral("4k3/P7/8/8/8/8/8/4K3 w - - 0 1")))
        qFatal("Bad tray setup");
    const auto empty = icon();
    move(game, "a8=Q+");
    game.finishPromotion(chess::PieceType::Queen);
    if (game.currentPly() != 1 || game.lastMove()->move.isCapture())
        qFatal("Expected quiet promotion");
    const auto promoted = icon();
    game.newGame();
    for (const auto* san : {"e4", "d5", "Nf3", "dxe4"})
        move(game, san);
    const auto pawn = icon();
    std::printf("controlHasPawn=%d quietPromotionHasPawn=%d unchanged=%d\n", empty != pawn, promoted == pawn,
        promoted == empty);
}

void flip(MainWindow& window, GameController& game)
{
    auto* view = window.findChild<BoardView*>();
    auto* scene = window.findChild<BoardScene*>();
    if (!view || !scene)
        qFatal("Board missing");
    window.activateWindow();
    view->setFocus();
    QTest::qWait(100);
    for (const bool lifted : {false, true}) {
        if (!game.setPositionFromFen(QStringLiteral("4k3/8/8/8/3Q4/8/8/4K3 w - - 0 1")))
            qFatal("Bad flip setup");
        const bool before = scene->isFlipped();
        const auto press = view->mapFromScene(geometry::squareCentre(Square::D4, before));
        const auto release = press + QPoint(5, 0);
        QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, press);
        if (lifted)
            QTest::mouseMove(view->viewport(), release);
        QTest::keyClick(view, Qt::Key_F);
        if (scene->isFlipped() == before)
            qFatal("Flip action did not run");
        QTest::mouseMove(view->viewport(), release);
        QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, release);
        std::printf("lifted=%d ply=%zu move=%s\n", lifted, game.currentPly(),
            game.lastMove() ? game.lastMove()->san.c_str() : "none");
    }
}

void failedSave(MainWindow& window, GameController& game, const GameArchive& archive)
{
    // The test profile is isolated by sessions.cpp. A directory in place of
    // the archive makes the actual QSaveFile commit fail on any platform.
    const auto path
        = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/games.json");
    if (!QDir().mkpath(path))
        qFatal("Could not block the archive");
    move(game, "e4");
    const auto id = game.gameId();
    const auto pgn = game.pgn();
    const auto newGame = [&] {
        QTimer::singleShot(50, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog)
                qFatal("Missing New game dialog");
            dialog->accept();
        });
        trigger(window, QStringLiteral("&New Game…"));
    };
    newGame();
    QApplication::clipboard()->setText(QString::fromStdString(chess::Game{}.fen()));
    trigger(window, QStringLiteral("&Paste Position (FEN)"));
    QTimer::singleShot(50, [] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box)
            qFatal("Missing close warning");
        box->reject();
    });
    const bool retained
        = !window.close() && game.gameId() == id && game.pgn() == pgn && archive.entries().isEmpty();
    if (!QDir().rmdir(path))
        qFatal("Could not unblock the archive");
    newGame();
    const auto rows = archive.entries();
    const auto saved = rows.isEmpty() ? std::nullopt : GameArchive::decode(rows.first());
    const bool recovered = saved && saved->id == id && saved->game.currentPly() == 1 && game.gameId() != id;
    std::printf("retained=%d recovered=%d\n", retained, recovered);
}

void customEngine(MainWindow& window, GameController& game, bool reset)
{
    const auto path = qEnvironmentVariable("CINES_TEST_ENGINE");
    if (path.isEmpty() || !QFileInfo(path).isExecutable())
        qFatal("Set CINES_TEST_ENGINE to a trusted Stockfish binary");
    const auto key = QStringLiteral("engine/stockfish");
    QSettings().setValue(key, path);
    MatchOptions match;
    match.computer = chess::Color::White;
    match.stockfish = path;
    QSignalSpy played(&game, &GameController::moveMade);
    QSignalSpy warnings(&game, &GameController::engineUnavailable);
    game.startMatch(match);
    if (!played.wait(10000) || game.options().stockfish != path)
        qFatal("Stockfish did not play");
    const auto id = game.snapshot().id;
    game.newGame();
    if (reset) {
        // Only this isolated process sees the second installation on PATH.
        const auto home = qgetenv("HOME");
        const auto system = QString::fromUtf8(home) + QStringLiteral("/stockfish");
        if (!QFile::link(path, system))
            qFatal("Could not link system Stockfish");
        qputenv("PATH", home + QDir::listSeparator().toLatin1() + qgetenv("PATH"));
        QSettings().remove(key);
    }
    window.statusBar()->clearMessage();
    QTimer::singleShot(50, [] {
        auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        if (!dialog)
            qFatal("History missing");
        dialog->accept();
    });
    trigger(window, QStringLiteral("Recent games…"));
    if (game.snapshot().id != id || (!reset && QSettings().value(key).toString() != path))
        qFatal("Wrong record or lost setting");
    const auto resumed = game.options().stockfish;
    if (reset) {
        const bool system = !resumed.isEmpty() && resumed == Engine::installedStockfish();
        const bool notice
            = window.statusBar()->currentMessage().contains(QStringLiteral("system installation"));
        std::printf("system=%d notice=%d\n", system, notice);
        return;
    }
    if (!window.statusBar()->currentMessage().isEmpty())
        qFatal("Unexpected fallback notice");
    std::printf("sameEngine=%d builtIn=%d warnings=%lld\n", resumed == path, resumed.isEmpty(),
        static_cast<long long>(warnings.size()));
}
} // namespace

int probes(const QString& name, MainWindow& window, GameController& game, const GameArchive& archive)
{
    if (name == QStringLiteral("failed-save"))
        failedSave(window, game, archive);
    else if (name == QStringLiteral("flag"))
        flag();
    else if (name == QStringLiteral("material"))
        material();
    else if (name == QStringLiteral("captures"))
        captures();
    else if (name == QStringLiteral("flip"))
        flip(window, game);
    else if (name == QStringLiteral("engine"))
        customEngine(window, game, false);
    else if (name == QStringLiteral("engine-reset"))
        customEngine(window, game, true);
    else if (name == QStringLiteral("stats")) {
        QTimer::singleShot(50, [] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                box->reject();
        });
        QApplication::clipboard()->setText(QStringLiteral("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
        trigger(window, QStringLiteral("&Paste Position (FEN)"));
        std::printf("ply=%zu localGames=%d\n", game.currentPly(), statistics(archive.entries()).localGames);
    } else
        return 2;
    return 0;
}

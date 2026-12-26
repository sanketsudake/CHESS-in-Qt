#include "MainWindow.hpp"

#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "CapturedTray.hpp"
#include "GameAnalysis.hpp"
#include "GameController.hpp"
#include "MoveListModel.hpp"
#include "NewGameDialog.hpp"
#ifdef CINES_MULTIPLAYER
#include "NetworkDialog.hpp"
#endif
#include "PieceRenderer.hpp"
#include "PromotionDialog.hpp"
#include "ReviewPanel.hpp"
#include "Study.hpp"
#include "StudyDialogs.hpp"
#include "Training.hpp"

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyleHints>
#include <QTableView>
#include <QVBoxLayout>

#include <array>

namespace cines {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , archive_(
          QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/games.json"))
    , controller_(new GameController(this))
    , scene_(new BoardScene(*controller_, this))
    , view_(new BoardView(*controller_, *scene_, this))
{
    setWindowTitle(tr("CINES"));

    // Settings are read before the menus are built, so each action is created
    // already showing the right state instead of being created wrong and
    // corrected a moment later.
    restoreSettings();
    buildMenus();

    // The board keeps whatever space is left after the panel and stays square
    // inside it; the panel is the part that gives way when the window narrows.
    auto* central = new QWidget(this);
    auto* layout = new QHBoxLayout(central);
    layout->addWidget(view_, 1);
    layout->addWidget(buildSidePanel(), 0);
    setCentralWidget(central);

    auto* status = new QLabel(controller_->statusText(), this);
    statusBar()->addWidget(status);
    connect(controller_, &GameController::positionChanged, status,
        [this, status] { status->setText(controller_->statusText()); });

    connect(controller_, &GameController::positionChanged, this, &MainWindow::onPositionChanged);
    connect(controller_, &GameController::positionChanged, this, &MainWindow::saveGame);
    connect(controller_, &GameController::moveMade, this, [this] {
        if (soundAction_->isChecked())
            QApplication::beep();
    });
    connect(controller_, &GameController::clockChanged, this, [this] {
        whiteTray_->update();
        blackTray_->update();
    });
    connect(controller_, &GameController::selectionChanged, scene_, &BoardScene::updateSelection);
    connect(controller_, &GameController::gameOver, this, &MainWindow::onGameOver);
    connect(controller_, &GameController::promotionRequested, this, &MainWindow::onPromotionRequested);

    // The move hints arrive before the position change, so the scene knows
    // what to animate by the time it rebuilds.
    connect(controller_, &GameController::moveMade, scene_,
        [this](const chess::Move& move, const QString&) { scene_->noteMovePlayed(move); });
    connect(controller_, &GameController::moveUndone, scene_, &BoardScene::noteMoveUndone);

    // Without this a refused move just snaps back in silence, and a player who
    // has missed a pin repeats the same drag with no idea why it will not go.
    connect(controller_, &GameController::illegalMoveAttempted, this,
        [this](chess::Square from, chess::Square to) {
            statusBar()->showMessage(GameController::describeIllegalMove(from, to), 2500);
        });

    // Following the desktop means following it as it changes, not only at
    // start-up.
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (themeChoice_ == ThemeChoice::FollowSystem) {
            applyTheme();
        }
    });

    connect(controller_, &GameController::engineUnavailable, this, [this] {
        statusBar()->showMessage(tr("Stockfish unavailable. Using the built-in opponent."), 5000);
    });
    applyTheme();
    onPositionChanged();
}

QWidget* MainWindow::buildSidePanel()
{
    auto* panel = new QWidget(this);
    panel->setFixedWidth(266);

    auto* outer = new QVBoxLayout(panel);
    outer->setContentsMargins(8, 0, 0, 0);
    auto* start = new QPushButton(tr("New game…"), panel);
    connect(start, &QPushButton::clicked, newAction_, &QAction::trigger);
    auto* recent = new QPushButton(tr("Recent games"), panel);
    connect(recent, &QPushButton::clicked, this, &MainWindow::openHistory);
    auto* actions = new QHBoxLayout;
    actions->addWidget(start);
    actions->addWidget(recent);
    outer->addLayout(actions);
    auto* layout = new QVBoxLayout;
    outer->addLayout(layout, 1);
    outer->addWidget(new ReviewPanel(*controller_, panel));
    auto* analysis = new QPushButton(analysisAction_->text(), panel);
    connect(analysis, &QPushButton::clicked, analysisAction_, &QAction::trigger);
    connect(analysisAction_, &QAction::enabledChanged, analysis, &QPushButton::setEnabled);
    outer->addWidget(analysis);
    auto* training = new QHBoxLayout;
    for (auto* action : {puzzlesAction_, statisticsAction_}) {
        auto* button = new QPushButton(action->text(), panel);
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::enabledChanged, button, &QPushButton::setEnabled);
        training->addWidget(button);
    }
    outer->addLayout(training);

    blackTray_ = new CapturedTray(*controller_, scene_->renderer(), chess::Color::Black, panel);
    whiteTray_ = new CapturedTray(*controller_, scene_->renderer(), chess::Color::White, panel);

    moveListModel_ = new MoveListModel(*controller_, this);
    moveListView_ = new QTableView(panel);
    moveListView_->setAccessibleName(tr("Game moves"));
    moveListView_->setModel(moveListModel_);
    moveListView_->setSelectionBehavior(QAbstractItemView::SelectItems);
    moveListView_->setSelectionMode(QAbstractItemView::SingleSelection);
    moveListView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    moveListView_->verticalHeader()->setVisible(false);
    moveListView_->setShowGrid(false);
    moveListView_->setFrameShape(QFrame::NoFrame);
    moveListView_->setAlternatingRowColors(true);
    moveListView_->horizontalHeader()->setHighlightSections(false);
    moveListView_->horizontalHeader()->setSectionResizeMode(
        MoveListModel::NumberColumn, QHeaderView::ResizeToContents);
    moveListView_->horizontalHeader()->setSectionResizeMode(MoveListModel::WhiteColumn, QHeaderView::Stretch);
    moveListView_->horizontalHeader()->setSectionResizeMode(MoveListModel::BlackColumn, QHeaderView::Stretch);

    // Clicking a move rewinds the board to it without discarding anything, so
    // the game can be read backwards and then continued.
    connect(moveListView_, &QTableView::clicked, this, &MainWindow::jumpToMove);

    layout->addWidget(blackTray_);
    layout->addWidget(moveListView_, 1);
    layout->addWidget(whiteTray_);

    const auto orientPanel = [layout](bool flipped) {
        layout->setDirection(flipped ? QBoxLayout::BottomToTop : QBoxLayout::TopToBottom);
    };
    orientPanel(scene_->isFlipped());
    connect(flipAction_, &QAction::toggled, panel, orientPanel);
    return panel;
}

void MainWindow::jumpToMove(const QModelIndex& index)
{
    const std::size_t ply = moveListModel_->plyAt(index);
    if (ply == 0) {
        return;
    }
    controller_->goToPly(ply);
}

void MainWindow::openPgn()
{
    const auto path
        = QFileDialog::getOpenFileName(this, tr("Open game"), {}, tr("Chess games (*.pgn);;All files (*)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
        QMessageBox::warning(this, tr("Open game"), tr("Choose a readable PGN file smaller than 1 MB."));
        return;
    }
    QString error;
    const auto study = readPgn(QString::fromUtf8(file.readAll()), error);
    if (!study) {
        QMessageBox::warning(this, tr("Open game"), error);
        return;
    }
    if (saveGame())
        controller_->restore(*study);
}

void MainWindow::savePgn()
{
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Save game"), QStringLiteral("CINES.pgn"), tr("Chess games (*.pgn)"));
    if (path.isEmpty())
        return;
    const auto bytes = controller_->pgn().toUtf8();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, tr("Save game"), file.errorString());
    }
}

bool MainWindow::saveGame()
{
    if (controller_->history().empty() && !controller_->isGameOver() && !controller_->liveTimed())
        return true;
    if (archive_.save(controller_->snapshot()))
        return true;
    statusBar()->showMessage(tr("Could not save the game. Use Copy Game to keep the moves."), 6000);
    return false;
}

void MainWindow::openHistory()
{
    const auto originalId = controller_->gameId();
    const auto entries = archive_.entries();
    if (entries.isEmpty()) {
        QMessageBox::information(
            this, tr("Recent games"), tr("Your games appear here after the first move."));
        return;
    }
    QStringList labels;
    for (const auto& entry : entries) {
        const auto date = QDateTime::fromString(entry.value(QStringLiteral("saved")).toString(), Qt::ISODate)
                              .toLocalTime();
        auto result = entry.value(QStringLiteral("result")).toString();
        if (GameArchive::clockExpired(entry)) {
            const auto outcome = GameArchive::recordedOutcome(entry);
            if (result.isEmpty() || outcome == chess::Outcome::Draw)
                result = GameController::timeoutText(outcome);
        }
        labels << tr("%1.  %2   ·   %3   ·   %4")
                      .arg(labels.size() + 1)
                      .arg(date.toString(QStringLiteral("d MMM  HH:mm")),
                          entry.value(QStringLiteral("computer")).toInt(-1) < 0 ? tr("Local")
                                                                                : tr("Computer"),
                          result.isEmpty()
                              ? tr("Resume at ply %1").arg(entry.value(QStringLiteral("ply")).toInt())
                              : result);
    }
    bool ok = false;
    const auto choice = QInputDialog::getItem(
        this, tr("Recent games"), tr("Choose a game to resume or review"), labels, 0, false, &ok);
    if (!ok)
        return;
    // The dialog runs a nested event loop. A timeout, engine reply or
    // rematch may have changed the match or the selected archive entry.
    const auto index = labels.indexOf(choice);
    if (index < 0 || controller_->gameId() != originalId || !archive_.entries().contains(entries.at(index))) {
        statusBar()->showMessage(tr("The game changed. Open Recent games again."), 5000);
        return;
    }
    const auto& selected = entries.at(index);
    auto saved = GameArchive::decode(selected);
    if (!saved) {
        QMessageBox::warning(this, tr("Recent games"), tr("The saved moves are invalid."));
        return;
    }
    if (saved->id == originalId || !saveGame())
        return;
    if (saved->options.computer)
        flipAction_->setChecked(saved->options.computer == chess::Color::White);
    controller_->restore(*saved);
    if (saved->options.computer && selected.value(QStringLiteral("stockfish")).toBool()) {
        const auto path = QSettings().value(QStringLiteral("engine/stockfish")).toString();
        if (saved->options.stockfish.isEmpty())
            statusBar()->showMessage(tr("Stockfish unavailable. Using the built-in opponent."), 5000);
        else if (path.isEmpty())
            statusBar()->showMessage(tr("No Stockfish path selected. Using the system installation."), 5000);
        else if (path != saved->options.stockfish)
            statusBar()->showMessage(
                tr("Selected Stockfish unavailable. Using the system installation."), 5000);
    }
}

void MainWindow::chooseNewGame()
{
    const auto options = chooseMatch(this, controller_->options());
    if (!options || !saveGame())
        return;
    if (options->computer) {
        flipAction_->setChecked(options->computer == chess::Color::White);
    }
    controller_->startMatch(*options);
}

void MainWindow::buildMenus()
{
    QMenu* gameMenu = menuBar()->addMenu(tr("&Game"));

    newAction_ = gameMenu->addAction(tr("&New Game…"));
    newAction_->setShortcut(QKeySequence::New);
    connect(newAction_, &QAction::triggered, this, &MainWindow::chooseNewGame);

#ifdef CINES_MULTIPLAYER
    auto* multiplayer = gameMenu->addAction(tr("Private multiplayer…"), this, [this] {
        if (!controller_->liveTimed() && !controller_->computerTurn())
            openNetworkGame(this, scene_->theme());
    });
    connect(gameMenu, &QMenu::aboutToShow, this, [this, multiplayer] {
        multiplayer->setEnabled(!controller_->liveTimed() && !controller_->computerTurn());
    });
#endif
    gameMenu->addAction(tr("Open PGN…"), QKeySequence::Open, this, &MainWindow::openPgn);
    gameMenu->addAction(tr("Save PGN…"), QKeySequence::Save, this, &MainWindow::savePgn);
    gameMenu->addAction(tr("Recent games…"), this, &MainWindow::openHistory);
    gameMenu->addSeparator();

    auto confirm = [this](const QString& title, const QString& prompt) {
        QMessageBox box(QMessageBox::Question, title, prompt, QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        connect(controller_, &GameController::positionChanged, &box, &QDialog::reject);
        return box.exec() == QMessageBox::Yes;
    };
    resignAction_ = gameMenu->addAction(tr("Resign…"), this, [this, confirm] {
        const auto prompt = controller_->sideToMove() == chess::Color::White
            ? tr("Resign as White? Black will win.")
            : tr("Resign as Black? White will win.");
        if (confirm(tr("Resign"), prompt))
            controller_->resign();
    });
    drawAction_ = gameMenu->addAction(tr("Offer draw…"), this, [this, confirm] {
        const auto prompt = controller_->sideToMove() == chess::Color::White
            ? tr("White offers a draw. Does Black accept?")
            : tr("Black offers a draw. Does White accept?");
        if (confirm(tr("Draw offer"), prompt))
            controller_->agreeDraw();
    });
    drawAction_->setObjectName(QStringLiteral("offerDraw"));
    resignAction_->setObjectName(QStringLiteral("resign"));
    gameMenu->addSeparator();

    undoAction_ = gameMenu->addAction(tr("&Undo"));
    undoAction_->setShortcut(QKeySequence::Undo);
    connect(undoAction_, &QAction::triggered, controller_, &GameController::undo);

    redoAction_ = gameMenu->addAction(tr("&Redo"));
    redoAction_->setShortcut(QKeySequence::Redo);
    connect(redoAction_, &QAction::triggered, controller_, &GameController::redo);

    gameMenu->addAction(tr("Previous position"), QKeySequence(Qt::Key_Left), this, [this] {
        if (controller_->canUndo())
            controller_->goToPly(controller_->currentPly() - 1);
    });
    gameMenu->addAction(tr("Next position"), QKeySequence(Qt::Key_Right), this, [this] {
        if (controller_->canRedo())
            controller_->goToPly(controller_->currentPly() + 1);
    });
    gameMenu->addSeparator();

    QAction* copyFen = gameMenu->addAction(tr("&Copy Position (FEN)"));
    copyFen->setShortcut(QKeySequence::Copy);
    connect(copyFen, &QAction::triggered, this, &MainWindow::copyFenToClipboard);

    QAction* pasteFen = gameMenu->addAction(tr("&Paste Position (FEN)"));
    pasteFen->setShortcut(QKeySequence::Paste);
    connect(pasteFen, &QAction::triggered, this, &MainWindow::pasteFenFromClipboard);

    QAction* copyPgn = gameMenu->addAction(tr("Copy &Game (PGN)"));
    copyPgn->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(copyPgn, &QAction::triggered, this, &MainWindow::copyPgnToClipboard);

    auto* study = menuBar()->addMenu(tr("&Study"));
    studyAction_ = study->addAction(tr("Study editor…"), this, [this] {
        auto edited = editStudy(this, scene_->theme(), controller_->pgn(), controller_->currentPly());
        if (edited && saveGame())
            controller_->restore(*edited);
    });
    openingsAction_ = study->addAction(tr("Opening explorer…"), this, [this] {
        auto line = exploreOpenings(this, scene_->theme(), controller_->game());
        if (line && saveGame())
            controller_->restore(*line);
    });
    editorAction_ = study->addAction(tr("Position editor…"), this, [this] {
        const auto fen = editPosition(this, scene_->theme(), controller_->position());
        if (fen && saveGame() && !controller_->setPositionFromFen(*fen))
            QMessageBox::warning(this, tr("Position editor"), controller_->lastPositionError());
    });

    auto* training = menuBar()->addMenu(tr("&Training"));
    analysisAction_ = training->addAction(tr("Analyse game…"), this,
        [this] { showGameAnalysis(controller_->game(), scene_->theme(), scene_->isFlipped(), this); });
    analysisAction_->setObjectName(QStringLiteral("analyseGame"));
    puzzlesAction_
        = training->addAction(tr("Puzzles"), this, [this] { showTraining(this, scene_->theme()); });
    statisticsAction_
        = training->addAction(tr("Statistics"), this, [this] { showStatistics(this, archive_); });
    training->addSeparator();
    training->addAction(tr("Clear board marks"), QKeySequence(Qt::Key_Escape), view_, &BoardView::clearMarks);
    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));

    viewMenu->addAction(tr("Keyboard play"), QKeySequence(Qt::Key_F6), view_, &BoardView::focusBoard);
    flipAction_ = viewMenu->addAction(tr("&Flip Board"));
    flipAction_->setShortcut(QKeySequence(Qt::Key_F));
    flipAction_->setCheckable(true);
    flipAction_->setChecked(scene_->isFlipped());
    connect(flipAction_, &QAction::toggled, scene_, &BoardScene::setFlipped);

    soundAction_ = viewMenu->addAction(tr("Move sound"));
    soundAction_->setCheckable(true);
    soundAction_->setChecked(QSettings().value(QStringLiteral("view/sound"), false).toBool());
    viewMenu->addSeparator();

    // Exclusive, because a board has one appearance at a time. Follow System
    // is first and is the default: matching the desktop is what most people
    // want, and the override exists for those who do not.
    auto* themeGroup = new QActionGroup(this);
    themeGroup->setExclusive(true);

    struct ThemeEntry {
        QString label;
        ThemeChoice choice;
    };
    const std::array<ThemeEntry, 3> entries{{
        {tr("Theme: Follow &System"), ThemeChoice::FollowSystem},
        {tr("Theme: &Light"), ThemeChoice::Light},
        {tr("Theme: &Dark"), ThemeChoice::Dark},
    }};

    for (const ThemeEntry& entry : entries) {
        QAction* action = viewMenu->addAction(entry.label);
        action->setCheckable(true);
        action->setData(static_cast<int>(entry.choice));
        themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, choice = entry.choice] { setThemeChoice(choice); });
        if (entry.choice == themeChoice_) {
            action->setChecked(true);
        }
    }

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction* about = helpMenu->addAction(tr("&About CINES"));
    connect(about, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::copyPgnToClipboard()
{
    QApplication::clipboard()->setText(controller_->pgn());
    statusBar()->showMessage(tr("Game copied"), 2000);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About CINES"),
        tr("<h3>CINES %1</h3>"
           "<p>Play offline against a friend or the computer, solve puzzles and review games.</p>"
           "<p>Free software under the Apache License, Version 2.0.</p>"
           "<p>Begun in 2012 by Sagar Rakshe, Nisarg Patel, Sanket Sudake and "
           "Nikhil Pachpande; rewritten in 2026.</p>")
            .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::setThemeChoice(ThemeChoice choice)
{
    themeChoice_ = choice;
    applyTheme();
}

void MainWindow::applyTheme()
{
    scene_->setTheme(themeFor(themeChoice_));
}

void MainWindow::restoreSettings()
{
    const QSettings settings;

    const int stored
        = settings.value(QStringLiteral("view/theme"), static_cast<int>(ThemeChoice::FollowSystem)).toInt();
    // A settings file can hold anything, including a value written by a later
    // version, so an unrecognised choice falls back rather than being cast.
    switch (stored) {
    case static_cast<int>(ThemeChoice::Light):
        themeChoice_ = ThemeChoice::Light;
        break;
    case static_cast<int>(ThemeChoice::Dark):
        themeChoice_ = ThemeChoice::Dark;
        break;
    default:
        themeChoice_ = ThemeChoice::FollowSystem;
        break;
    }

    scene_->setFlipped(settings.value(QStringLiteral("view/flipped"), false).toBool());

    // restoreGeometry reports whether the saved bytes were usable -- they may
    // have been written by another version, or name a screen that is no longer
    // attached. Falling back to a default size beats opening off-screen.
    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (geometry.isEmpty() || !restoreGeometry(geometry)) {
        resize(980, 800);
    }
}

void MainWindow::saveSettings() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("view/theme"), static_cast<int>(themeChoice_));
    settings.setValue(QStringLiteral("view/flipped"), scene_->isFlipped());
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!saveGame()) {
        const auto choice = QMessageBox::warning(this, tr("Game not saved"),
            tr("Close without saving? Choose Cancel to keep playing or copy the game."),
            QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
        if (choice != QMessageBox::Discard) {
            event->ignore();
            return;
        }
    }
    QSettings().setValue(QStringLiteral("view/sound"), soundAction_->isChecked());
    saveSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::onPositionChanged()
{
    scene_->rebuildPieces();

    // The panel is derived from the same position, so it is refreshed here
    // rather than kept in step by its own signal wiring.
    moveListView_->setSelectionMode(
        controller_->liveTimed() ? QAbstractItemView::NoSelection : QAbstractItemView::SingleSelection);
    moveListModel_->refresh();
    moveListView_->setCurrentIndex(moveListModel_->indexOfCurrentPly());
    whiteTray_->refresh();
    blackTray_->refresh();

    const bool available
        = !controller_->liveTimed() && (!controller_->computerTurn() || controller_->canRedo());
    resignAction_->setEnabled(controller_->canResign());
    drawAction_->setEnabled(controller_->canOfferDraw());
    studyAction_->setEnabled(available);
    openingsAction_->setEnabled(available);
    editorAction_->setEnabled(available);
    puzzlesAction_->setEnabled(available);
    analysisAction_->setEnabled(available && !controller_->history().empty());
    statisticsAction_->setEnabled(available);
    undoAction_->setEnabled(controller_->canUndo());
    redoAction_->setEnabled(controller_->canRedo());
}

void MainWindow::onGameOver(chess::Outcome outcome, chess::TerminalReason reason)
{
    Q_UNUSED(outcome);
    Q_UNUSED(reason);

    // The status bar already carries the detail; the box is what makes the end
    // of the game impossible to miss.
    QMessageBox result(
        QMessageBox::Information, tr("Game over"), controller_->statusText(), QMessageBox::NoButton, this);
    auto* rematch = result.addButton(tr("Rematch"), QMessageBox::AcceptRole);
    auto* start = result.addButton(tr("New game…"), QMessageBox::ActionRole);
    result.addButton(tr("Review game"), QMessageBox::RejectRole);
    result.exec();
    if (result.clickedButton() == rematch) {
        if (saveGame())
            controller_->startMatch(controller_->options());
    } else if (result.clickedButton() == start) {
        chooseNewGame();
    }
}

void MainWindow::onPromotionRequested(chess::Square from, chess::Square to, chess::Color color)
{
    Q_UNUSED(from);
    Q_UNUSED(to);

    PromotionDialog dialog(color, scene_->renderer(), this);
    dialog.exec();

    // A dismissed dialog yields PieceType::None, which the controller reads as
    // "abandon the move".
    controller_->finishPromotion(dialog.chosenPiece());
}

void MainWindow::copyFenToClipboard()
{
    QApplication::clipboard()->setText(controller_->fen());
    statusBar()->showMessage(tr("Position copied"), 2000);
}

void MainWindow::pasteFenFromClipboard()
{
    const QString text = QApplication::clipboard()->text();
    // The clock keeps running between move saves. Capture that debit before
    // replacing the game ID, even when no move has been made yet.
    if (!saveGame())
        return;
    if (!controller_->setPositionFromFen(text)) {
        // Say what was wrong with it. "Does not hold a position" is unhelpful
        // when the record parsed and was simply not a board that could occur.
        statusBar()->showMessage(
            tr("Cannot use that position: %1").arg(controller_->lastPositionError()), 5000);
    }
}

} // namespace cines

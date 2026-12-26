#include "GameController.hpp"
#include "MainWindow.hpp"
#include "Study.hpp"
#include "Training.hpp"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QInputDialog>
#include <QJsonDocument>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <cstdio>

using namespace cines;

int probes(const QString& name, MainWindow& window, GameController& game, const GameArchive& archive);

void trigger(MainWindow& window, const QString& name)
{
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->text() == name && action->isEnabled()) {
            action->trigger();
            return;
        }
    }
    qFatal("Missing or disabled action %s", qPrintable(name));
}

void click(QMessageBox* box, const QString& label)
{
    for (auto* button : box->buttons()) {
        if (button->text() == label) {
            button->click();
            return;
        }
    }
    qFatal("Missing result button");
}

namespace {
QString remaining(qint64 ms, int seconds)
{
    if (!seconds)
        return QStringLiteral("off");
    if (!ms)
        return QStringLiteral("flag");
    return ms <= seconds * 1000 - 500 ? QStringLiteral("spent") : QStringLiteral("fresh");
}

class Recorder {
public:
    Recorder(GameController& game, const GameArchive& archive)
        : game_(game)
        , archive_(archive)
        , id_(game.snapshot().id)
    {
        timer_.start();
        record("Start");
    }

    void record(const char* event)
    {
        const auto now = game_.snapshot();
        const auto original = originalRecord();
        const auto side = static_cast<std::size_t>(game_.sideToMove());
        const auto savedMs = original.remaining[static_cast<std::size_t>(original.game.sideToMove())];
        const auto saved = remaining(savedMs, original.options.seconds);
        const auto active = now.id == id_ ? QStringLiteral("original")
            : now.study                   ? QStringLiteral("review")
            : now.options.seconds         ? QStringLiteral("rematch")
                                          : QStringLiteral("other");
        const auto name = QString::fromLatin1(event);
        if (name == QStringLiteral("Open"))
            picker_ = saved;
        if (name == QStringLiteral("Accept"))
            picker_ = QStringLiteral("closed");
        const auto pgn = game_.pgn();
        const auto result = pgn.trimmed().section(QChar(u'\n'), -1).section(QChar(u' '), -1);
        QString error;
        const bool reopens = readPgn(pgn, error).has_value();
        QJsonObject session{{QStringLiteral("active"), active},
            {QStringLiteral("ply"), int(game_.currentPly())},
            {QStringLiteral("clock"), remaining(now.remaining[side], now.options.seconds)},
            {QStringLiteral("saved"), saved}, {QStringLiteral("storedPly"), int(original.game.currentPly())},
            {QStringLiteral("picker"), picker_}};
        QJsonObject state{{QStringLiteral("session"), session}, {QStringLiteral("result"), result},
            {QStringLiteral("length"), int(game_.history().size())}, {QStringLiteral("reopens"), reopens}};
        QJsonObject action{{QStringLiteral("name"), name}, {QStringLiteral("nid"), QStringLiteral("gui")},
            {QStringLiteral("state"), state}, {QStringLiteral("ms"), now.remaining[side]},
            {QStringLiteral("savedMs"), savedMs}, {QStringLiteral("error"), error},
            {QStringLiteral("completed"), statistics(archive_.entries()).localGames}};
        QJsonObject line{{QStringLiteral("tag"), QStringLiteral("trace")},
            {QStringLiteral("ts"), QString::number(timer_.nsecsElapsed())},
            {QStringLiteral("event"), action}};
        std::puts(QJsonDocument(line).toJson(QJsonDocument::Compact).constData());
        std::fflush(stdout);
    }

private:
    SavedGame originalRecord() const
    {
        for (const auto& row : archive_.entries()) {
            if (row.value(QStringLiteral("id")).toString() == id_.toString()) {
                if (auto entry = GameArchive::decode(row))
                    return *entry;
            }
        }
        qFatal("Original record missing or unreadable");
    }
    GameController& game_;
    const GameArchive& archive_;
    QUuid id_;
    QElapsedTimer timer_;
    QString picker_ = QStringLiteral("closed");
};

void session(const QString& scenario, MainWindow& window, GameController& game, const GameArchive& archive)
{
    MatchOptions options;
    options.seconds = qEnvironmentVariableIsSet("CINES_FULL_MINUTE") ? 60 : 3;
    game.startMatch(options);
    Recorder trace(game, archive);
    if (scenario == QStringLiteral("deadline")) {
        // Freeze event delivery, not the elapsed clock. Paste in the gap
        // after expiry but before the timer callback can publish the result.
        QApplication::clipboard()->setText(game.fen());
        QTest::qSleep(options.seconds * 1000 + 20);
        if (game.isGameOver() || game.snapshot().remaining[0] != 0)
            qFatal("Missed pre-tick expiry");
        trigger(window, QStringLiteral("&Paste Position (FEN)"));
        trace.record("PasteAtExpiry");
        return;
    }
    const bool history = scenario == QStringLiteral("history");
    const bool replay = scenario == QStringLiteral("replay");
    const bool editing = scenario == QStringLiteral("edit");
    const bool switching = scenario == QStringLiteral("clock") || scenario == QStringLiteral("control");
    if (scenario == QStringLiteral("review") || editing || replay || switching) {
        game.selectSquare(chess::Square::E2);
        if (!game.moveTo(chess::Square::E4))
            qFatal("e4 rejected");
        trace.record("Play");
    }

    if (switching) {
        QTest::qWait(1100);
        trace.record("Spend");
        if (scenario == QStringLiteral("clock")) {
            QApplication::clipboard()->setText(game.fen());
            trigger(window, QStringLiteral("&Paste Position (FEN)"));
            trace.record("Paste");
        } else {
            QTimer::singleShot(25, [] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog)
                    qFatal("New game missing");
                for (auto* combo : dialog->findChildren<QComboBox*>())
                    if (combo->itemText(0) == QStringLiteral("Untimed"))
                        combo->setCurrentIndex(0);
                dialog->accept();
            });
            trigger(window, QStringLiteral("&New Game…"));
            trace.record("New");
        }
    }

    bool opened = false;
    bool expired = false;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &window, [&] {
        auto* widget = QApplication::activeModalWidget();
        if (auto* box = qobject_cast<QMessageBox*>(widget)) {
            if (expired)
                qFatal("Unexpected second timeout");
            expired = true;
            trace.record("Timeout");
            click(box, history ? QStringLiteral("Rematch") : QStringLiteral("Review game"));
        } else if (auto* dialog = qobject_cast<QInputDialog*>(widget)) {
            if (!opened) {
                trace.record("Open");
                opened = true;
            }
            if (history && !expired)
                return;
            if (history)
                trace.record("Rematch");
            poll.stop();
            dialog->accept();
        }
    });
    poll.start(25);
    if (history || switching || scenario == QStringLiteral("same")) {
        trigger(window, QStringLiteral("Recent games…"));
        trace.record("Accept");
    } else {
        while (!expired)
            QTest::qWait(25);
        poll.stop();
        if (scenario == QStringLiteral("review") || editing || replay) {
            trigger(window, QStringLiteral("Previous position"));
            trace.record("Review");
            if (editing || replay) {
                game.selectSquare(replay ? chess::Square::E2 : chess::Square::D2);
                if (!game.moveTo(replay ? chess::Square::E4 : chess::Square::D4))
                    qFatal("Review move rejected");
                trace.record(replay ? "Replay" : "Edit");
                return;
            }
            trigger(window, QStringLiteral("Next position"));
            trace.record("Forward");
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir dir(QDir::currentPath() + QStringLiteral("/build/specular/home-XXXXXX"));
    if (!dir.isValid())
        return 2;
    const auto home = dir.path();
    qputenv("HOME", home.toUtf8());
    qputenv("CFFIXED_USER_HOME", home.toUtf8());
    qputenv("XDG_DATA_HOME", home.toUtf8() + "/data");
    QApplication app(argc, argv);
    QTimer::singleShot(80000, [] { qFatal("Session timed out"); });
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("CINES verification"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home);
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!data.startsWith(home + QChar(u'/')))
        qFatal("Refusing to use non-temporary archive");
    const GameArchive archive(data + QStringLiteral("/games.json"));
    MainWindow window;
    window.show();
    auto* game = window.findChild<GameController*>();
    if (!game)
        return 2;
    const auto name = QString::fromLocal8Bit(argv[1]);
    if (QStringList{QStringLiteral("history"), QStringLiteral("clock"), QStringLiteral("control"),
            QStringLiteral("review"), QStringLiteral("import"), QStringLiteral("edit"),
            QStringLiteral("same"), QStringLiteral("deadline"), QStringLiteral("replay")}
            .contains(name)) {
        session(name, window, *game, archive);
        return 0;
    }
    return probes(name, window, *game, archive);
}

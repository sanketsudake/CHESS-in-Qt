#include "NewGameDialog.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSettings>

#include <array>

namespace cines {
QString levelName(Level level)
{
    switch (level) {
    case Level::Beginner:
        return QObject::tr("Beginner");
    case Level::Casual:
        return QObject::tr("Casual");
    case Level::Intermediate:
        return QObject::tr("Intermediate");
    case Level::Advanced:
        return QObject::tr("Advanced");
    }
    return {};
}

std::optional<MatchOptions> chooseMatch(QWidget* parent, const MatchOptions& current)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("New game"));
    auto* form = new QFormLayout(&dialog);
    form->setContentsMargins(24, 20, 24, 20);
    form->setVerticalSpacing(12);
    dialog.setMinimumWidth(380);
    auto* mode = new QComboBox;
    mode->addItems({QObject::tr("Two players"), QObject::tr("Computer")});
    mode->setCurrentIndex(current.computer ? 1 : 0);
    form->addRow(QObject::tr("Opponent"), mode);
    auto* color = new QComboBox;
    color->addItems({QObject::tr("White"), QObject::tr("Black"), QObject::tr("Random")});
    color->setCurrentIndex(current.computer == chess::Color::White ? 1 : 0);
    form->addRow(QObject::tr("Play as"), color);
    auto* strength = new QComboBox;
    for (const auto level : {Level::Beginner, Level::Casual, Level::Intermediate, Level::Advanced}) {
        strength->addItem(levelName(level));
    }
    strength->setCurrentIndex(static_cast<int>(current.level));
    form->addRow(QObject::tr("Difficulty"), strength);
    auto* engine = new QComboBox;
    engine->addItem(QObject::tr("Built-in"));
    const QString key = QStringLiteral("engine/stockfish");
    const QString path = QSettings().value(key, Engine::installedStockfish()).toString();
    if (!path.isEmpty() && QFileInfo(path).isExecutable()) {
        engine->addItem(QStringLiteral("Stockfish"), path);
        engine->setCurrentIndex(current.computer && current.stockfish.isEmpty() ? 0 : 1);
        engine->setToolTip(path);
    }
    form->addRow(QObject::tr("Engine"), engine);
    auto* browse = new QPushButton(QObject::tr("Choose Stockfish executable…"));
    browse->setAutoDefault(false);
    form->addRow(QString(), browse);
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&dialog, engine] {
        const auto selected
            = QFileDialog::getOpenFileName(&dialog, QObject::tr("Choose a trusted Stockfish executable"));
        if (!selected.isEmpty()) {
            if (engine->count() > 1)
                engine->removeItem(1);
            engine->addItem(QStringLiteral("Stockfish"), selected);
            engine->setToolTip(selected);
            engine->setCurrentIndex(1);
        }
    });
    auto toggle = [=](int index) {
        form->setRowVisible(color, index == 1);
        form->setRowVisible(strength, index == 1);
        form->setRowVisible(engine, index == 1);
        form->setRowVisible(browse, index == 1);
        form->parentWidget()->adjustSize();
    };
    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog, toggle);
    auto* clock = new QComboBox;
    constexpr std::array<int, 5> minutes{0, 1, 3, 5, 10};
    constexpr std::array<int, 5> increments{0, 0, 2, 0, 5};
    clock->addItems(
        {QObject::tr("Untimed"), QObject::tr("Bullet · 1 min"), QObject::tr("Blitz · 3 min + 2 s"),
            QObject::tr("Blitz · 5 min"), QObject::tr("Rapid · 10 min + 5 s")});
    for (std::size_t i = 0; i < minutes.size(); ++i) {
        if (minutes[i] * 60 == current.seconds)
            clock->setCurrentIndex(static_cast<int>(i));
    }
    form->addRow(QObject::tr("Time control"), clock);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QObject::tr("Start game"));
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    toggle(mode->currentIndex());
    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;
    MatchOptions options;
    const auto preset = static_cast<std::size_t>(clock->currentIndex());
    options.seconds = 60 * minutes[preset];
    options.increment = increments[preset];
    if (mode->currentIndex() == 1) {
        const int choice
            = color->currentIndex() == 2 ? QRandomGenerator::global()->bounded(2) : color->currentIndex();
        options.computer = choice == 0 ? chess::Color::Black : chess::Color::White;
        options.level = static_cast<Level>(strength->currentIndex());
        options.stockfish = engine->currentData().toString();
        if (!options.stockfish.isEmpty())
            QSettings().setValue(key, options.stockfish);
    }
    return options;
}
} // namespace cines

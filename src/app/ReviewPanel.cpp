#include "ReviewPanel.hpp"
#include "GameController.hpp"
#include "Study.hpp"
#include "chess/San.hpp"

#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace cines {

ReviewPanel::ReviewPanel(GameController& controller, QWidget* parent)
    : QWidget(parent)
    , controller_(controller)
    , opening_(new QLabel(this))
    , note_(new QLabel(this))
    , hint_(new QPushButton(tr("Hint"), this))
    , review_(new QPushButton(tr("Review move"), this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    row->addWidget(hint_);
    row->addWidget(review_);
    opening_->setAlignment(Qt::AlignCenter);
    auto title = font();
    title.setBold(true);
    opening_->setFont(title);
    note_->setTextFormat(Qt::PlainText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignCenter);
    layout->addWidget(opening_);
    layout->addWidget(note_);
    layout->addLayout(row);
    connect(hint_, &QPushButton::clicked, this, [this] { analyse(false); });
    connect(review_, &QPushButton::clicked, this, [this] { analyse(true); });
    connect(&controller_, &GameController::positionChanged, this, &ReviewPanel::refresh);
    connect(&engine_, &Engine::ready, this, &ReviewPanel::describe);
    refresh();
}

void ReviewPanel::refresh()
{
    engine_.cancel();
    const auto name = openingName(controller_.game());
    opening_->setText(name);
    opening_->setVisible(!name.isEmpty());
    note_->clear();
    note_->hide();
    hint_->setEnabled(!controller_.isGameOver() && !controller_.computerTurn() && !controller_.liveTimed());
    review_->setEnabled(controller_.canUndo() && (!controller_.computerTurn() || controller_.canRedo()));
}

void ReviewPanel::analyse(bool previous)
{
    previous_ = previous;
    auto game = controller_.game();
    MatchOptions options;
    options.level = Level::Advanced;
    std::optional<chess::Move> compare;
    if (previous) {
        compare = game.lastMove()->move;
        game.undo();
    } else {
        options.stockfish
            = QSettings().value(QStringLiteral("engine/stockfish"), Engine::installedStockfish()).toString();
    }
    note_->setText(tr("Thinking…"));
    note_->show();
    engine_.search(game, options, compare);
}

void ReviewPanel::describe(const Suggestion& result)
{
    if (!result.move.isValid())
        return;
    auto game = controller_.game();
    if (previous_)
        game.undo();
    const auto san = QString::fromStdString(chess::san::toSan(game.position(), result.move));
    if (!previous_) {
        note_->setText(tr("Try %1  ·  %2 → %3")
                .arg(san, QString::fromStdString(chess::toString(result.move.from)),
                    QString::fromStdString(chess::toString(result.move.to))));
        return;
    }
    const auto played = QString::fromStdString(controller_.lastMove()->san);
    const QString verdict = result.loss >= 300 ? tr("Blunder")
        : result.loss >= 100                   ? tr("Mistake")
                                               : tr("Alternative");
    if (result.loss == 0) {
        note_->setText(tr("%1 is a top choice in a three-ply search.").arg(played));
    } else {
        const auto cost = result.loss >= 10000
            ? tr("Mate threat")
            : tr("Estimated loss %1 pawns").arg(result.loss / 100.0, 0, 'f', 2);
        note_->setText(tr("%1 · %2\nTry %3 instead. %4.").arg(played, verdict, san, cost));
    }
}
} // namespace cines

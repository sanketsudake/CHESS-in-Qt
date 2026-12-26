#include "GameAnalysis.hpp"

#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "Engine.hpp"
#include "GameController.hpp"

#include <QDialog>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace cines {
namespace {

QString scoreText(int score)
{
    if (std::abs(score) >= 30000)
        return score > 0 ? QObject::tr("+Mate") : QObject::tr("−Mate");
    return (score > 0 ? QStringLiteral("+") : QString()) + QString::number(score / 100.0, 'f', 2);
}

QString verdict(int loss)
{
    if (loss >= 300)
        return QObject::tr("Blunder");
    if (loss >= 100)
        return QObject::tr("Mistake");
    return loss == 0 ? QObject::tr("Best") : QObject::tr("Good");
}

QString moveLabel(const AnalysisMove& move)
{
    return QString::number(move.number)
        + (move.side == chess::Color::White ? QStringLiteral(".") : QStringLiteral("…"));
}

// White's advantage is always above the centre line, even with the board
// flipped. Compress large scores so a mate cannot flatten the rest of the game.
class EvaluationGraph final : public QWidget {
public:
    explicit EvaluationGraph(QTableWidget& table)
        : table_(table)
    {
        setObjectName(QStringLiteral("evaluationGraph"));
        setMinimumHeight(92);
        setMaximumHeight(145);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(tr("Game evaluation from White's perspective"));
        setToolTip(tr("Select a point to see that move. Up favours White, down favours Black."));
    }

    void append(const AnalysisMove& move)
    {
        if (scores_.empty()) {
            const int sign = move.side == chess::Color::White ? 1 : -1;
            scores_.push_back(move.whiteScore + sign * move.loss);
        }
        scores_.push_back(move.whiteScore);
        if (move.loss >= 300)
            blunders_.append(scores_.size() - 1);
        update();
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        const int count = table_.rowCount();
        if (!count || event->button() != Qt::LeftButton)
            return;
        const auto area = plot();
        const auto x = (event->position().x() - area.left()) / area.width();
        table_.setCurrentCell(std::clamp(qRound(x * count) - 1, 0, count - 1), 0);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto area = plot();
        const qreal mid = area.center().y();
        const bool dark = palette().base().color().lightness() < 128;
        const QColor up(dark ? 0x62c8ad : 0x16775d);
        const QColor down(dark ? 0x9cafff : 0x405790);
        p.setPen(Qt::NoPen);
        p.setBrush(palette().base());
        p.drawRoundedRect(QRectF(rect()), 7, 7);
        p.setPen(palette().text().color());
        p.drawText(QRectF(0, area.top(), area.left(), area.height() / 2), Qt::AlignCenter, tr("White"));
        p.drawText(QRectF(0, mid, area.left(), area.height() / 2), Qt::AlignCenter, tr("Black"));
        p.setPen(QPen(palette().mid(), 1, Qt::DashLine));
        p.drawLine(QPointF(area.left(), mid), QPointF(area.right(), mid));
        if (scores_.size() < 2)
            return;
        const auto point = [&](qsizetype i) {
            return QPointF(
                area.left() + area.width() * static_cast<double>(i) / static_cast<double>(scores_.size() - 1),
                mid - area.height() * 0.48 * std::tanh(scores_[i] / 380.0));
        };
        QPolygonF curve;
        for (qsizetype i = 0; i < scores_.size(); ++i)
            curve << point(i);
        auto fill = curve;
        fill << QPointF(area.right(), mid) << QPointF(area.left(), mid);
        for (const bool upper : {true, false}) {
            p.save();
            p.setClipRect(QRectF(
                area.left() - 2, upper ? area.top() - 2 : mid, area.width() + 4, area.height() / 2 + 2));
            const auto ink = upper ? up : down;
            auto tint = ink;
            tint.setAlpha(60);
            p.setBrush(tint);
            p.setPen(Qt::NoPen);
            p.drawPolygon(fill);
            p.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(curve);
            p.restore();
        }
        const auto warning = dark ? QColor(0xffac91) : QColor(0xac3823);
        p.setPen(QPen(palette().base(), 1.5));
        p.setBrush(warning);
        for (const auto index : blunders_)
            p.drawEllipse(point(index), 4, 4);
        const int row = table_.currentRow();
        if (row < 0)
            return;
        const auto chosen = point(row + 1);
        p.setPen(QPen(palette().text(), 1));
        p.drawLine(QPointF(chosen.x(), area.top()), QPointF(chosen.x(), area.bottom()));
        p.setBrush(blunders_.contains(row + 1) ? QBrush(warning) : palette().text());
        p.setPen(QPen(palette().base(), 2));
        p.drawEllipse(chosen, 5, 5);
    }

private:
    QRectF plot() const
    {
        return QRectF(rect()).adjusted(fontMetrics().horizontalAdvance(tr("White")) + 16, 9, -10, -9);
    }

    QTableWidget& table_;
    QList<int> scores_;
    QList<qsizetype> blunders_;
};

class AnalysisDialog final : public QDialog {
public:
    AnalysisDialog(const chess::Game& game, const Theme& theme, bool flipped, QWidget* parent)
        : QDialog(parent)
        , game_(game)
    {
        setWindowTitle(tr("Game analysis"));
        setObjectName(QStringLiteral("gameAnalysis"));
        next_->setObjectName(QStringLiteral("nextBlunder"));
        alternative_->setObjectName(QStringLiteral("bestMove"));
        details_->setObjectName(QStringLiteral("selectedMove"));
        resize(1020, 650);
        auto* layout = new QHBoxLayout(this);
        layout->setSpacing(16);
        auto* board = new QVBoxLayout;
        auto* scene = new BoardScene(preview_, this);
        scene->setAnimationEnabled(false);
        scene->setTheme(theme);
        scene->setFlipped(flipped);
        connect(&preview_, &GameController::positionChanged, scene, &BoardScene::rebuildPieces);
        auto* view = new BoardView(preview_, *scene, this);
        view->setAttribute(Qt::WA_TransparentForMouseEvents);
        view->setFocusPolicy(Qt::NoFocus);
        view->setMinimumSize(250, 250);
        board->addWidget(view, 1);
        auto* controls = new QHBoxLayout;
        details_->setWordWrap(true);
        controls->addWidget(details_, 1);
        alternative_->setCheckable(true);
        alternative_->setAutoDefault(false);
        alternative_->setEnabled(false);
        controls->addWidget(alternative_);
        board->addLayout(controls);
        layout->addLayout(board, 5);

        auto* report = new QVBoxLayout;
        auto* title = new QLabel(tr("Estimated accuracy"), this);
        auto heading = title->font();
        heading.setBold(true);
        heading.setPointSizeF(heading.pointSizeF() + 2);
        title->setFont(heading);
        report->addWidget(title);
        summary_->setObjectName(QStringLiteral("analysisSummary"));
        auto numbers = summary_->font();
        numbers.setPointSizeF(numbers.pointSizeF() + 1);
        summary_->setFont(numbers);
        summary_->setToolTip(tr("Each move starts at 100 points. A loss of three pawns leaves about 37 "
                                "points. Each side's score is its average."));
        report->addWidget(summary_);
        report->addWidget(graph_, 1);
        table_->setObjectName(QStringLiteral("analysisMoves"));
        table_->setColumnCount(5);
        table_->setHorizontalHeaderLabels({tr("Move"), tr("Played"), tr("Best"), tr("Eval"), tr("Review")});
        table_->horizontalHeaderItem(3)->setToolTip(
            tr("Evaluation after the move in pawns. Positive favours White."));
        table_->verticalHeader()->hide();
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->setSelectionMode(QAbstractItemView::SingleSelection);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setAlternatingRowColors(true);
        table_->setShowGrid(false);
        table_->setMinimumWidth(385);
        table_->setMinimumHeight(125);
        report->addWidget(table_, 3);
        progress_->setRange(0, static_cast<int>(game_.history().size()));
        progress_->setFormat(tr("Analysing %v / %m"));
        progress_->setValue(0);
        report->addWidget(progress_);
        auto* note = new QLabel(tr("Local three-ply estimates. Positive scores favour White."), this);
        note->setWordWrap(true);
        report->addWidget(note);
        auto* actions = new QHBoxLayout;
        next_->setAutoDefault(false);
        next_->setEnabled(false);
        actions->addWidget(next_);
        actions->addStretch();
        auto* close = new QPushButton(tr("Close"), this);
        close->setAutoDefault(false);
        actions->addWidget(close);
        report->addLayout(actions);
        layout->addLayout(report, 4);

        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(next_, &QPushButton::clicked, this, [this] {
            for (int i = 1; i <= table_->rowCount(); ++i) {
                const int row = (table_->currentRow() + i) % table_->rowCount();
                if (work_.resultAt(row).loss >= 300) {
                    table_->setCurrentCell(row, 0);
                    break;
                }
            }
        });
        connect(alternative_, &QPushButton::clicked, this, [this] { showMove(); });
        connect(table_, &QTableWidget::currentCellChanged, this, [this](int row, int, int previous, int) {
            if (row != previous && row >= 0) {
                alternative_->setChecked(false);
                showMove();
                graph_->update();
            }
        });
        connect(&work_, &QFutureWatcher<AnalysisMove>::resultReadyAt, this,
            [this](int index) { append(work_.resultAt(index)); });
        connect(&work_, &QFutureWatcher<AnalysisMove>::finished, progress_, &QWidget::hide);
        table_->setFocus();
        work_.setFuture(analyseGame(game_));
    }

    ~AnalysisDialog() override { work_.cancel(); }

private:
    static QString accuracyText(const Accuracy& accuracy)
    {
        const auto percent = accuracy.percent();
        return percent ? QString::number(*percent) + QChar(u'%') : QStringLiteral("—");
    }

    void append(const AnalysisMove& move)
    {
        (move.side == chess::Color::White ? white_ : black_).add(move.loss);
        if (move.loss >= 300)
            ++blunders_;
        next_->setEnabled(blunders_ > 0);
        summary_->setText(
            tr("White  <b>%1</b> &nbsp; · &nbsp; Black  <b>%2</b> &nbsp; · &nbsp; Blunders  <b>%3</b>")
                .arg(accuracyText(white_), accuracyText(black_))
                .arg(blunders_));
        graph_->append(move);
        const int row = table_->rowCount();
        table_->insertRow(row);
        int column = 0;
        for (const auto& text :
            {moveLabel(move), move.played, move.best, scoreText(move.whiteScore), verdict(move.loss)}) {
            auto* item = new QTableWidgetItem(text);
            item->setTextAlignment(Qt::AlignCenter);
            if (column == 4 && move.loss >= 100) {
                auto font = table_->font();
                font.setBold(true);
                item->setFont(font);
                if (move.loss >= 300)
                    item->setForeground(table_->palette().base().color().lightness() < 128
                            ? QColor(0xffac91)
                            : QColor(0xac3823));
            }
            table_->setItem(row, column++, item);
        }
        progress_->setValue(row + 1);
        if (row == 0)
            table_->setCurrentCell(0, 0);
    }

    void showMove()
    {
        const int row = table_->currentRow();
        const auto move = work_.resultAt(row);
        game_.goToPly(static_cast<std::size_t>(row));
        const bool best = alternative_->isChecked();
        SavedGame position;
        position.study = true;
        position.game.reset(game_.position());
        position.game.play(best ? move.alternative : game_.history()[static_cast<std::size_t>(row)].move);
        preview_.restore(position);
        alternative_->setEnabled(move.loss > 0);
        alternative_->setText(best ? tr("Show played move") : tr("Show best move"));
        const auto info = best ? tr("Best move") : verdict(move.loss);
        auto label = tr("%1 %2  ·  %3").arg(moveLabel(move), best ? move.best : move.played, info);
        if (!best && move.loss > 0)
            label += move.loss >= 10000 ? tr("  ·  Mate threat")
                                        : tr("  ·  Lost %1 pawns").arg(move.loss / 100.0, 0, 'f', 2);
        details_->setText(label);
    }

    chess::Game game_;
    GameController preview_;
    Accuracy white_;
    Accuracy black_;
    int blunders_ = 0;
    QTableWidget* table_ = new QTableWidget(this);
    EvaluationGraph* graph_ = new EvaluationGraph(*table_);
    QPushButton* alternative_ = new QPushButton(tr("Show best move"), this);
    QPushButton* next_ = new QPushButton(tr("Next blunder"), this);
    QLabel* details_ = new QLabel(tr("Analysing…"), this);
    QLabel* summary_ = new QLabel(this);
    QProgressBar* progress_ = new QProgressBar(this);
    QFutureWatcher<AnalysisMove> work_;
};
} // namespace

void showGameAnalysis(const chess::Game& game, const Theme& theme, bool flipped, QWidget* parent)
{
    if (!game.history().empty())
        AnalysisDialog(game, theme, flipped, parent).exec();
}

} // namespace cines

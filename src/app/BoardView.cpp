#include "BoardView.hpp"

#include "BoardGeometry.hpp"
#include "BoardScene.hpp"
#include "GameController.hpp"

#include <QAccessible>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

namespace cines {
namespace {

// Below this the press is a click, not a drag. Without it a click with a
// twitchy hand would pick the piece up and put it straight back.
constexpr int kDragThresholdPixels = 4;

bool boardKey(int key)
{
    return key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Down
        || key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space || key == Qt::Key_Escape
        || key == Qt::Key_T;
}
} // namespace

BoardView::BoardView(GameController& controller, BoardScene& scene, QWidget* parent)
    : QGraphicsView(&scene, parent)
    , controller_(controller)
    , boardScene_(scene)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("Chessboard"));
    setAccessibleDescription(tr("Press F6 to play. Use arrows to move and Space to select. Escape exits."));
    connect(&controller, &GameController::positionChanged, this, [this] {
        if (!chess::isValid(cursor_))
            return;
        if (testAttribute(Qt::WA_TransparentForMouseEvents)) {
            leaveKeyboard();
            return;
        }
        const auto* last = controller_.lastMove();
        if (last) {
            announce(tr("Last move %1. %2").arg(QString::fromStdString(last->san), controller_.statusText()));
        } else {
            announceCursor();
        }
    });
    setRenderHint(QPainter::Antialiasing, true);
    setRenderHint(QPainter::SmoothPixmapTransform, true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    setTransformationAnchor(QGraphicsView::NoAnchor);

    // The board grows and shrinks with the window rather than scrolling, so a
    // drag must not be interpreted as a rubber band selection.
    setDragMode(QGraphicsView::NoDrag);

    connect(&controller, &GameController::positionChanged, this, &BoardView::clearMarks);
    connect(&scene, &BoardScene::draggedPieceInvalidated, this, &BoardView::cancelDrag);
    connect(&scene, &BoardScene::orientationChanged, this, [this] {
        cancelDrag();
        markFrom_ = chess::Square::None;
    });
}

QSize BoardView::sizeHint() const
{
    return {560, 560};
}

void BoardView::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    fitBoard();
}

void BoardView::fitBoard()
{
    fitInView(geometry::boardRect(), Qt::KeepAspectRatio);
}

chess::Square BoardView::squareUnder(const QPoint& viewPosition) const
{
    return geometry::squareAt(mapToScene(viewPosition), boardScene_.isFlipped());
}

void BoardView::clearMarks()
{
    markFrom_ = chess::Square::None;
    marks_.clear();
    viewport()->update();
}

void BoardView::focusBoard()
{
    if (testAttribute(Qt::WA_TransparentForMouseEvents) || focusPolicy() == Qt::NoFocus)
        return;
    cancelDrag();
    setFocus(Qt::ShortcutFocusReason);
    cursor_ = controller_.selectedSquare();
    if (!chess::isValid(cursor_))
        cursor_ = controller_.sideToMove() == chess::Color::White ? chess::Square::E2 : chess::Square::E7;
    announceCursor();
}

void BoardView::announceCursor()
{
    if (!chess::isValid(cursor_))
        return;
    if (testAttribute(Qt::WA_TransparentForMouseEvents)) {
        leaveKeyboard();
        return;
    }
    viewport()->update();
    const auto piece = controller_.position().board.pieceAt(cursor_);
    const QStringList pieces{
        tr("empty"), tr("pawn"), tr("knight"), tr("bishop"), tr("rook"), tr("queen"), tr("king")};
    auto description = QString::fromStdString(chess::toString(cursor_)) + QChar(u' ');
    if (!piece.isEmpty())
        description += piece.color == chess::Color::White ? tr("White ") : tr("Black ");
    description += pieces.at(static_cast<int>(piece.type));
    if (controller_.selectedSquare() == cursor_) {
        QStringList squares;
        for (const auto target : controller_.legalTargets())
            squares << QString::fromStdString(chess::toString(target));
        description += tr(". Selected. Legal moves include %1").arg(squares.join(QStringLiteral(", ")));
    } else if (controller_.legalTargets().contains(cursor_))
        description += tr(". Legal destination");
    description += QStringLiteral(". ") + controller_.statusText();
    announce(description);
}

void BoardView::announce(const QString& description)
{
    setAccessibleDescription(description);
    if (QAccessible::isActive()) {
        QAccessibleAnnouncementEvent announcement(this, description);
        QAccessible::updateAccessibility(&announcement);
    }
}

void BoardView::leaveKeyboard()
{
    if (!chess::isValid(cursor_))
        return;
    cursor_ = chess::Square::None;
    setAccessibleDescription(tr("Press F6 to play. Use arrows to move and Space to select. Escape exits."));
    viewport()->update();
}

void BoardView::focusOutEvent(QFocusEvent* event)
{
    leaveKeyboard();
    QGraphicsView::focusOutEvent(event);
}

bool BoardView::event(QEvent* event)
{
    // Reserve arrows only while the cursor is active. Otherwise the
    // window shortcuts still step through the recorded game.
    if (event->type() == QEvent::ShortcutOverride && chess::isValid(cursor_)
        && !testAttribute(Qt::WA_TransparentForMouseEvents)) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->modifiers() == Qt::NoModifier && boardKey(key->key())) {
            key->accept();
            return true;
        }
    }
    return QGraphicsView::event(event);
}

void BoardView::keyPressEvent(QKeyEvent* event)
{
    const auto key = event->key();
    if (!chess::isValid(cursor_) || testAttribute(Qt::WA_TransparentForMouseEvents)
        || event->modifiers() != Qt::NoModifier || !boardKey(key)) {
        QGraphicsView::keyPressEvent(event);
        return;
    }
    event->accept();
    if (key == Qt::Key_T) {
        const auto message = controller_.options().seconds > 0
            ? tr("White %1. Black %2. %3")
                  .arg(controller_.timeLeft(chess::Color::White), controller_.timeLeft(chess::Color::Black),
                      controller_.statusText())
            : tr("Untimed. %1").arg(controller_.statusText());
        announce(message);
        return;
    }
    if (key == Qt::Key_Escape) {
        controller_.clearSelection();
        leaveKeyboard();
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
        if (event->isAutoRepeat())
            return;
        if (controller_.legalTargets().contains(cursor_)) {
            controller_.moveTo(cursor_);
            return;
        }
        if (controller_.selectedSquare() == cursor_)
            controller_.clearSelection();
        else
            controller_.selectSquare(cursor_);
    } else {
        const int direction = boardScene_.isFlipped() ? -1 : 1;
        const int dx = key == Qt::Key_Left ? -direction : key == Qt::Key_Right ? direction : 0;
        const int dy = key == Qt::Key_Down ? -direction : key == Qt::Key_Up ? direction : 0;
        const auto next = chess::makeSquare(
            static_cast<int>(chess::fileOf(cursor_)) + dx, static_cast<int>(chess::rankOf(cursor_)) + dy);
        if (chess::isValid(next))
            cursor_ = next;
    }
    announceCursor();
}

void BoardView::drawForeground(QPainter* painter, const QRectF&)
{
    if (chess::isValid(cursor_) && !testAttribute(Qt::WA_TransparentForMouseEvents)) {
        const auto rect = geometry::squareRect(cursor_, boardScene_.isFlipped()).adjusted(5, 5, -5, -5);
        painter->save();
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(Qt::black, 8));
        painter->drawRect(rect);
        painter->setPen(QPen(Qt::white, 4));
        painter->drawRect(rect);
        painter->restore();
    }
    const QColor ink(0, 158, 130, 218);
    for (const auto& [from, to] : marks_) {
        const QLineF line(geometry::squareCentre(from, boardScene_.isFlipped()),
            geometry::squareCentre(to, boardScene_.isFlipped()));
        painter->save();
        painter->setPen(QPen(ink, 10, Qt::SolidLine, Qt::RoundCap));
        painter->setBrush(Qt::NoBrush);
        if (from == to) {
            painter->drawEllipse(line.p1(), 42, 42);
        } else {
            painter->translate(line.p1());
            painter->rotate(-line.angle());
            const auto length = line.length();
            painter->drawLine(QLineF(0, 0, length - 28, 0));
            painter->setBrush(ink);
            painter->setPen(Qt::NoPen);
            painter->drawPolygon(QPolygonF{{length, 0}, {length - 29, -19}, {length - 29, 19}});
        }
        painter->restore();
    }
}

void BoardView::mousePressEvent(QMouseEvent* event)
{
    leaveKeyboard();
    if (event->button() == Qt::RightButton) {
        cancelDrag();
        markFrom_ = squareUnder(event->pos());
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QGraphicsView::mousePressEvent(event);
        return;
    }

    const chess::Square square = squareUnder(event->pos());
    pressedSquare_ = square;
    pressedAt_ = event->pos();

    // Pressing a legal target while a piece is selected completes the move,
    // which is the click-then-click path.
    if (chess::isValid(controller_.selectedSquare()) && controller_.legalTargets().contains(square)) {
        controller_.moveTo(square);
        pressedSquare_ = chess::Square::None;
        return;
    }

    controller_.selectSquare(square);
    event->accept();
}

void BoardView::mouseMoveEvent(QMouseEvent* event)
{
    if (!chess::isValid(pressedSquare_) || pressedSquare_ != controller_.selectedSquare()) {
        QGraphicsView::mouseMoveEvent(event);
        return;
    }

    if (!isDragging()) {
        // Measured from where the button actually went down, in view pixels.
        // Measuring from the square's centre would mean any press away from
        // dead centre was already past the threshold, so a plain click would
        // pick the piece up and put it straight back.
        if ((event->pos() - pressedAt_).manhattanLength() < kDragThresholdPixels) {
            return;
        }
        boardScene_.liftPiece(pressedSquare_);
    }

    boardScene_.moveLiftedPieceTo(mapToScene(event->pos()));
    event->accept();
}

bool BoardView::isDragging() const
{
    return boardScene_.hasLiftedPiece();
}

void BoardView::cancelDrag()
{
    boardScene_.dropLiftedPiece();
    pressedSquare_ = chess::Square::None;
}

void BoardView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton) {
        cancelDrag();
        const auto from = std::exchange(markFrom_, chess::Square::None);
        const auto to = squareUnder(event->pos());
        if (chess::isValid(from) && chess::isValid(to)) {
            const auto mark = std::pair{from, to};
            if (!marks_.removeOne(mark))
                marks_.append(mark);
            viewport()->update();
        }
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        // A right or middle button coming up during a drag ends it. Leaving
        // the drag live would let the eventual left release play a move to
        // wherever the cursor had wandered.
        cancelDrag();
        QGraphicsView::mouseReleaseEvent(event);
        return;
    }

    if (!isDragging()) {
        pressedSquare_ = chess::Square::None;
        QGraphicsView::mouseReleaseEvent(event);
        return;
    }

    const chess::Square target = squareUnder(event->pos());

    // The move goes first: a successful one rebuilds the pieces and takes the
    // lifted item with it, and dropping beforehand would leave the scene
    // briefly showing a piece on two squares. Afterwards the drop is a no-op
    // unless something is still lifted -- a refused move, or a promotion
    // waiting on the dialog.
    if (chess::isValid(target)) {
        controller_.moveTo(target);
    }
    boardScene_.dropLiftedPiece();

    pressedSquare_ = chess::Square::None;
    event->accept();
}

} // namespace cines

#pragma once

#include "ChessMetaTypes.hpp"
#include "chess/Types.hpp"

#include <QGraphicsView>
#include <QList>

#include <utility>

namespace cines {

class BoardScene;
class GameController;

// Turns mouse events into squares and hands them to the controller.
//
// The view owns no game state. It knows where the board is on screen and
// nothing about what a legal move is, which is why it can support click-then-
// click and drag-and-drop through the same two controller calls.
class BoardView : public QGraphicsView {
    Q_OBJECT

public:
    BoardView(GameController& controller, BoardScene& scene, QWidget* parent = nullptr);

    [[nodiscard]] qsizetype markCount() const { return marks_.size(); }
    void clearMarks();
    void focusBoard();
    [[nodiscard]] QSize sizeHint() const override;

protected:
    // Keeps the board square and fully visible at any window size. This is the
    // whole reason the scene works in its own coordinate space.
    void resizeEvent(QResizeEvent* event) override;

    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

public slots:
    // Abandons a drag in progress and puts the piece back. The board calls
    // this when it rebuilds -- a flip or a theme change deletes the item being
    // dragged, and a view that still believed the drag was live would play a
    // move to wherever the button happened to come up.
    void cancelDrag();

private:
    [[nodiscard]] chess::Square squareUnder(const QPoint& viewPosition) const;
    void fitBoard();
    void announceCursor();
    void announce(const QString& description);
    void leaveKeyboard();
    chess::Square cursor_ = chess::Square::None;

    // Whether a piece is currently being dragged. Asked of the scene rather
    // than mirrored in a member: the scene owns the lifted item, and a copy of
    // that fact here could only ever be a second thing to keep in step.
    [[nodiscard]] bool isDragging() const;

    GameController& controller_;
    BoardScene& boardScene_;

    // Where the press landed, so a release on the same square reads as a click
    // rather than as a zero-length drag.
    chess::Square pressedSquare_ = chess::Square::None;

    // The press position itself, in view coordinates. The drag threshold is
    // measured from here: measuring from the square's centre instead would
    // mean any press away from dead centre already exceeded the threshold.
    QPoint pressedAt_;

    // Keep marks in chess coordinates so they follow the board when flipped.
    chess::Square markFrom_ = chess::Square::None;
    QList<std::pair<chess::Square, chess::Square>> marks_;
};

} // namespace cines

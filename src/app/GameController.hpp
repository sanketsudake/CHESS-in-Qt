#pragma once

#include "ChessMetaTypes.hpp"
#include "GameArchive.hpp"
#include "chess/Game.hpp"
#include "chess/Rules.hpp"
#include "chess/Types.hpp"
#include <QTimer>

#include <QList>
#include <QObject>
#include <QString>

#include <optional>

namespace cines {

// The only place the user interface and the rules meet.
//
// Widgets know about clicks and squares; chess::Game knows about moves and
// legality. Everything that translates between the two lives here, so no
// widget ever reasons about castling, en passant or whose turn it is. That
// separation is the direct answer to the 2012 Tile, which was board square,
// piece, painter and rule engine at once.
//
// Widgets observe through signals rather than reading the Game, which keeps
// them from depending on more of it than they use.
class GameController : public QObject {
    Q_OBJECT

public:
    explicit GameController(QObject* parent = nullptr);

    [[nodiscard]] const chess::Position& position() const { return game_.position(); }

    // The position the game began from, which is not always the usual one.
    // The move list numbers from it.
    [[nodiscard]] const chess::Position& startPosition() const { return game_.startPosition(); }
    [[nodiscard]] chess::Color sideToMove() const { return game_.sideToMove(); }
    [[nodiscard]] const std::vector<chess::PlayedMove>& history() const { return game_.history(); }
    [[nodiscard]] std::size_t currentPly() const { return game_.currentPly(); }

    // The square the player has picked up, or Square::None.
    [[nodiscard]] chess::Square selectedSquare() const { return selected_; }

    // Where the selected piece may legally go. Empty when nothing is selected.
    [[nodiscard]] const QList<chess::Square>& legalTargets() const { return legalTargets_; }

    // The move that produced the current position, for highlighting where the
    // last piece came from. Null at the start of a game.
    [[nodiscard]] const chess::PlayedMove* lastMove() const { return game_.lastMove(); }

    [[nodiscard]] bool isGameOver() const { return terminalReason_ != chess::TerminalReason::None; }
    [[nodiscard]] bool canUndo() const { return !remote_ && !liveTimed() && game_.canUndo(); }
    [[nodiscard]] bool canRedo() const { return !remote_ && !liveTimed() && game_.canRedo(); }

    // True when that side's king is currently attacked, which the board draws
    // differently.
    [[nodiscard]] bool isInCheck(chess::Color color) const;

    // A sentence for the status bar: whose turn it is, or how the game ended.
    [[nodiscard]] QString statusText() const;
    [[nodiscard]] static QString timeoutText(chess::Outcome outcome);

    // Why a move was refused, phrased for the player. Beside statusText so
    // that all the sentences the interface shows are written in one place.
    [[nodiscard]] static QString describeIllegalMove(chess::Square from, chess::Square to);

    [[nodiscard]] QString fen() const;

    // The whole game as PGN, for "copy game". Uses the player names below in
    // the tag pairs.
    [[nodiscard]] QString pgn() const;

    [[nodiscard]] const chess::Game& game() const { return game_; }
    [[nodiscard]] bool studying() const { return study_; }
    [[nodiscard]] QUuid gameId() const { return gameId_; }
    [[nodiscard]] SavedGame snapshot() const;
    void restore(const SavedGame& saved);
    [[nodiscard]] bool liveTimed() const { return options_.seconds > 0 && !isGameOver(); }
    [[nodiscard]] QString timeLeft(chess::Color side) const { return clock_.display(side); }
    [[nodiscard]] chess::Outcome outcome() const { return chess::outcomeFor(terminalReason_, sideToMove()); }
    [[nodiscard]] const MatchOptions& options() const { return options_; }
    [[nodiscard]] bool computerTurn() const { return !isGameOver() && options_.computer == sideToMove(); }

    [[nodiscard]] bool canResign() const
    {
        return !remote_ && !study_ && !isGameOver() && !computerTurn() && !game_.canRedo()
            && !pendingPromotion_;
    }
    [[nodiscard]] bool canOfferDraw() const { return canResign() && !options_.computer; }

    [[nodiscard]] bool hasTimeControl() const { return options_.seconds > 0 || remoteTimed_; }
#ifdef CINES_MULTIPLAYER
    void showRoom(const chess::Game& game, bool allowMove, const QString& status);
    void showRoomClock(bool timed, qint64 white, qint64 black);
#endif

public slots:
    void newGame();
    bool resign();
    bool agreeDraw();
    void startMatch(const MatchOptions& options);

    // Sets up a position directly, for "paste FEN". Does nothing and returns
    // false when the text is not a position, or describes a board that could
    // not have occurred in a game. See lastPositionError for why.
    bool setPositionFromFen(const QString& text);

    // Why the last setPositionFromFen was refused, for the status bar. Empty
    // after a successful one.
    [[nodiscard]] QString lastPositionError() const { return lastPositionError_; }

    // A click, or the start of a drag. Selecting an empty square, an enemy
    // piece, or a piece with no legal move clears the selection instead.
    void selectSquare(chess::Square square);
    void clearSelection();

    // A click on a second square, or a drop. Returns false when the move is
    // not legal, which the board answers by putting the piece back.
    //
    // A pawn arriving on the far rank does not move yet: the controller emits
    // promotionRequested and waits for finishPromotion.
    bool moveTo(chess::Square square);

    // Answers promotionRequested. Passing PieceType::None abandons the move,
    // which is what closing the dialog means.
    void finishPromotion(chess::PieceType piece);

    void undo();
    void redo();

    // Rewinds the board to a point in the history without discarding it, which
    // is what clicking an entry in the move list does.
    void goToPly(std::size_t ply);

signals:
#ifdef CINES_MULTIPLAYER
    void moveRequested(const QString& uci);
#endif
    // The board should redraw from scratch: a move, an undo, a new game.
    void positionChanged();
    void engineUnavailable();
    void clockChanged();

    void moveMade(const chess::Move& move, const QString& san);

    // The move that was just taken back. The board plays it in reverse, which
    // is what makes undo readable rather than a sudden change of position.
    void moveUndone(const chess::Move& move);

    void selectionChanged(chess::Square selected, const QList<chess::Square>& targets);

    // A pawn reached the far rank and the player must choose a piece. The
    // controller holds the move until finishPromotion answers.
    void promotionRequested(chess::Square from, chess::Square to, chess::Color color);

    void gameOver(chess::Outcome outcome, chess::TerminalReason reason);

    // For the status bar and for a board that wants to shake the square. Not
    // an error: clicking the wrong square is ordinary.
    void illegalMoveAttempted(chess::Square from, chess::Square to);

private:
    bool timeExpired();
    void refreshAfterPositionChange(bool notify = true);
    void beginReview();
    MatchClock clock_;
    QTimer tick_;
    bool study_ = false;
    bool remote_ = false;
    bool remoteTimed_ = false;
#ifdef CINES_MULTIPLAYER
    bool allowMove_ = false;
    QString roomStatus_;
#endif
    QJsonObject headers_;
    QUuid gameId_ = QUuid::createUuid();
    void setSelection(chess::Square square);

    bool playBoardMove(const chess::Move& move);
    void announceMove();
    bool finishGame(chess::TerminalReason reason);
    chess::TerminalReason finish_ = chess::TerminalReason::None;
    Engine engine_;
    MatchOptions options_;
    chess::Game game_;

    // Worked out once whenever the position changes, because deciding it means
    // generating every legal move. Reading it from statusText, isGameOver and
    // the gameOver signal otherwise cost three or four generations of the same
    // answer for one move.
    chess::TerminalReason terminalReason_ = chess::TerminalReason::None;

    chess::Square selected_ = chess::Square::None;
    QList<chess::Square> legalTargets_;
    QString lastPositionError_;

    // Set between promotionRequested and finishPromotion. While it holds a
    // value the board is showing a position the player has already left.
    std::optional<chess::Move> pendingPromotion_;
};

} // namespace cines

#include "GameController.hpp"

#include "chess/Fen.hpp"
#include "chess/MoveGenerator.hpp"
#include "chess/Pgn.hpp"
#include "chess/Rules.hpp"

#include <QCoreApplication>
#include <QDate>
#include <QJsonArray>

namespace cines {
namespace {

QString describeColor(chess::Color color)
{
    return color == chess::Color::White ? QCoreApplication::translate("GameController", "White")
                                        : QCoreApplication::translate("GameController", "Black");
}

const char* computerName(const MatchOptions& options)
{
    return options.stockfish.isEmpty() ? "CINES" : "Stockfish";
}

} // namespace

GameController::GameController(QObject* parent)
    : QObject(parent)
    , terminalReason_(game_.terminalReason())
{
    tick_.setInterval(100);
    connect(&tick_, &QTimer::timeout, this, [this] {
        if (!timeExpired())
            emit clockChanged();
    });
    connect(&engine_, &Engine::ready, this, [this](const Suggestion& answer) {
        if (!computerTurn() || canRedo() || timeExpired() || !game_.play(answer.move)) {
            return;
        }
        if (answer.usedFallback) {
            options_.stockfish.clear();
            emit engineUnavailable();
        }
        announceMove();
    });
}

#ifdef CINES_MULTIPLAYER
// A room board only projects committed positions. All input paths meet at
// playBoardMove, including drag, keyboard moves and the promotion dialog.
void GameController::showRoom(const chess::Game& game, bool allowMove, const QString& status)
{
    remote_ = true;
    allowMove_ = allowMove;
    roomStatus_ = status;
    options_ = {};
    finish_ = chess::TerminalReason::None;
    pendingPromotion_.reset();
    game_ = game;
    refreshAfterPositionChange(false);
}

void GameController::showRoomClock(bool timed, qint64 white, qint64 black)
{
    if (remote_) {
        remoteTimed_ = timed;
        clock_.reset({white, black}, 0);
        emit clockChanged();
    }
}
#endif

void GameController::newGame()
{
    startMatch({});
}

void GameController::startMatch(const MatchOptions& options)
{
    if (remote_)
        return;
    gameId_ = QUuid::createUuid();
    headers_ = {};
    study_ = false;
    finish_ = chess::TerminalReason::None;
    options_ = options;
    const qint64 initial = static_cast<qint64>(options_.seconds) * 1000;
    clock_.reset({initial, initial}, options_.increment);
    game_.reset();
    pendingPromotion_.reset();
    refreshAfterPositionChange();
}

bool GameController::setPositionFromFen(const QString& text)
{
    if (remote_)
        return false;
    chess::fen::ParseResult result = chess::fen::parse(text.trimmed().toStdString());
    if (const auto* failure = std::get_if<chess::fen::ParseError>(&result)) {
        lastPositionError_ = QString::fromStdString(failure->message);
        return false;
    }

    const auto& position = std::get<chess::Position>(result);

    // Parsing proves the record is well formed, not that the board could ever
    // have occurred. Everything downstream is written for positions that can
    // occur -- move generation in particular sizes its list for the 218 moves
    // a real position can offer -- so an impossible board is refused here
    // rather than played from.
    const chess::PositionError legality = chess::validatePosition(position);
    if (legality != chess::PositionError::None) {
        lastPositionError_ = QString::fromUtf8(
            chess::describe(legality).data(), static_cast<qsizetype>(chess::describe(legality).size()));
        return false;
    }

    lastPositionError_.clear();
    gameId_ = QUuid::createUuid();
    clock_.reset({}, 0);
    headers_ = {};
    study_ = false;
    finish_ = chess::TerminalReason::None;
    options_ = {};
    game_.reset(position);
    pendingPromotion_.reset();
    refreshAfterPositionChange();
    return true;
}

void GameController::selectSquare(chess::Square square)
{
#ifdef CINES_MULTIPLAYER
    if (remote_ && !allowMove_)
        return;
#endif
    // Picking up a piece is only meaningful for the side to move, and only
    // when it has somewhere to go. Anything else is a click on the board.
    if (!chess::isValid(square) || isGameOver() || computerTurn()) {
        clearSelection();
        return;
    }

    const chess::Piece piece = position().board.pieceAt(square);
    if (piece.isEmpty() || piece.color != sideToMove()) {
        clearSelection();
        return;
    }

    setSelection(square);
}

void GameController::clearSelection()
{
    if (!chess::isValid(selected_)) {
        return;
    }
    selected_ = chess::Square::None;
    legalTargets_.clear();
    emit selectionChanged(selected_, legalTargets_);
}

void GameController::setSelection(chess::Square square)
{
    QList<chess::Square> targets;

    for (const chess::Move& move : game_.legalMoves()) {
        if (move.from != square) {
            continue;
        }
        // The four promotions of one pawn push share a destination, and the
        // board only needs the square once.
        if (!targets.contains(move.to)) {
            targets.append(move.to);
        }
    }

    // A piece with nowhere to go -- a fully pinned knight, say -- is not
    // selected at all. Highlighting it would invite the player to drag it
    // around only for every drop to be refused.
    if (targets.isEmpty()) {
        clearSelection();
        return;
    }

    selected_ = square;
    legalTargets_ = targets;
    emit selectionChanged(selected_, legalTargets_);
}

bool GameController::moveTo(chess::Square square)
{
    if (!chess::isValid(selected_) || !chess::isValid(square) || timeExpired()) {
        return false;
    }

    const chess::Square from = selected_;
    const std::optional<chess::Move> candidate = game_.legalMoves().findAnyBetween(from, square);

    // A promotion is four moves sharing from and to. Ask which one rather than
    // silently choosing a queen, and hold the move until the answer arrives.
    // The rules say whether a choice is needed; the interface does not guess.
    if (candidate && candidate->isPromotion()) {
        pendingPromotion_ = *candidate;
        emit promotionRequested(from, square, sideToMove());
        return true;
    }

    return playBoardMove({from, square});
}

void GameController::finishPromotion(chess::PieceType piece)
{
    if (!pendingPromotion_ || timeExpired()) {
        return;
    }

    const chess::Move pending = *pendingPromotion_;
    pendingPromotion_.reset();

    // PieceType::None means the player dismissed the dialog. The pawn stays
    // where it was and the selection is dropped.
    if (piece == chess::PieceType::None) {
        clearSelection();
        return;
    }

    if (!playBoardMove({pending.from, pending.to, piece}))
        clearSelection();
}

bool GameController::playBoardMove(const chess::Move& move)
{
#ifdef CINES_MULTIPLAYER
    if (remote_) {
        if (!allowMove_ || !game_.legalMoves().contains(move.from, move.to, move.promotion)) {
            emit illegalMoveAttempted(move.from, move.to);
            return false;
        }
        clearSelection();
        allowMove_ = false;
        emit moveRequested(QString::fromStdString(move.toUci()));
        return true;
    }
#endif
    // Replaying the next move in a study is navigation. Matching includes
    // the promotion choice and preserves the rest of the line and its score.
    if (study_ && game_.canRedo() && history()[currentPly()].move == move) {
        redo();
        return true;
    }
    if (!game_.play(move)) {
        emit illegalMoveAttempted(move.from, move.to);
        return false;
    }
    announceMove();
    return true;
}

void GameController::announceMove()
{
    if (study_) {
        headers_.remove(QStringLiteral("Result"));
        const auto key = QStringLiteral("Annotations");
        auto notes = headers_.value(key).toArray();
        while (notes.size() > static_cast<qsizetype>(game_.currentPly()))
            notes.removeLast();
        if (notes.isEmpty())
            headers_.remove(key);
        else
            headers_.insert(key, notes);
    }
    clock_.completeTurn();
    const chess::PlayedMove& played = game_.history().back();
    emit moveMade(played.move, QString::fromStdString(played.san));
    refreshAfterPositionChange();
}

SavedGame GameController::snapshot() const
{
    SavedGame saved;
    saved.id = gameId_;
    saved.options = options_;
    saved.game = game_;
    saved.study = study_;
    saved.headers = headers_;
    saved.finish = finish_;
    saved.remaining = clock_.snapshot();
    if (isGameOver()) {
        saved.result = statusText();
    } else if (liveTimed() && saved.remaining[static_cast<std::size_t>(sideToMove())] == 0) {
        // A save can run between the deadline and the next timer callback.
        // Derive the label from the exact times that will go to disk.
        saved.result = timeoutText(saved.outcome());
    }
    return saved;
}

void GameController::restore(const SavedGame& saved)
{
    if (remote_)
        return;
    study_ = saved.study;
    finish_ = saved.finish;
    headers_ = saved.headers;
    game_ = saved.game;
    gameId_ = saved.id;
    options_ = saved.options;
    clock_.reset(saved.remaining, options_.increment);
    pendingPromotion_.reset();
    refreshAfterPositionChange(false);
}

bool GameController::timeExpired()
{
    if (!liveTimed() || clock_.left(sideToMove()) > 0)
        return false;
    refreshAfterPositionChange();
    return true;
}

bool GameController::resign()
{
    return canResign() && finishGame(chess::TerminalReason::Resignation);
}

bool GameController::agreeDraw()
{
    return canOfferDraw() && finishGame(chess::TerminalReason::DrawAgreement);
}

bool GameController::finishGame(chess::TerminalReason reason)
{
    // Freeze the time exactly once. A flag can fall in the confirmation dialog.
    clock_.stop();
    if (timeExpired())
        return false;
    finish_ = reason;
    refreshAfterPositionChange();
    return true;
}

void GameController::beginReview()
{
    if (isGameOver() && !study_) {
        study_ = true;
        finish_ = chess::TerminalReason::None;
        // Navigation preserves the original line and its adjudication. Only
        // announceMove removes the result when the player edits that line.
        headers_.insert(QStringLiteral("Result"), QString::fromStdString(chess::pgn::resultToken(outcome())));
        if (options_.computer) {
            const auto side = *options_.computer == chess::Color::White ? QStringLiteral("White")
                                                                        : QStringLiteral("Black");
            headers_.insert(side, QString::fromLatin1(computerName(options_)));
        }
        options_ = {};
        clock_.reset({}, 0);
        gameId_ = QUuid::createUuid();
    }
}

void GameController::undo()
{
    if (!canUndo())
        return;
    beginReview();
    // Read the move before undoing: afterwards lastMove names the move before
    // it, not the one being taken back.
    const chess::PlayedMove* undone = game_.lastMove();
    const std::optional<chess::Move> move = undone != nullptr ? std::optional{undone->move} : std::nullopt;

    if (!game_.undo()) {
        return;
    }

    // Take back a reply and the human move that prompted it together.
    if (options_.computer == sideToMove() && game_.canUndo()) {
        game_.undo();
    }
    pendingPromotion_.reset();
    if (move) {
        emit moveUndone(*move);
    }
    refreshAfterPositionChange();
}

void GameController::redo()
{
    if (!canRedo() || !game_.redo()) {
        return;
    }

    if (options_.computer == sideToMove() && game_.canRedo()) {
        game_.redo();
    }
    const chess::PlayedMove* replayed = game_.lastMove();
    if (replayed != nullptr) {
        emit moveMade(replayed->move, QString::fromStdString(replayed->san));
    }
    refreshAfterPositionChange();
}

void GameController::goToPly(std::size_t ply)
{
    if (remote_ || liveTimed() || ply == currentPly() || ply > history().size())
        return;
    beginReview();
    if (!game_.goToPly(ply)) {
        return;
    }
    pendingPromotion_.reset();
    refreshAfterPositionChange();
}

void GameController::refreshAfterPositionChange(bool notify)
{
    engine_.cancel();
    terminalReason_ = game_.terminalReason();
    if (terminalReason_ == chess::TerminalReason::None)
        terminalReason_ = finish_;
    if (liveTimed() && clock_.left(sideToMove()) == 0) {
        terminalReason_ = chess::timeoutReason(position());
        pendingPromotion_.reset();
    }
    if (liveTimed()) {
        clock_.start(sideToMove());
        tick_.start();
    } else {
        clock_.stop();
        tick_.stop();
    }

    // Any change of position invalidates the selection, because the piece that
    // was picked up has either moved or is no longer the side to move's.
    selected_ = chess::Square::None;
    legalTargets_.clear();

    emit selectionChanged(selected_, legalTargets_);
    if (computerTurn() && !canRedo()) {
        engine_.search(game_, options_);
    }
    emit positionChanged();

    if (notify && isGameOver() && !study_) {
        emit gameOver(chess::outcomeFor(terminalReason_, sideToMove()), terminalReason_);
    }
}

bool GameController::isInCheck(chess::Color color) const
{
    return chess::isInCheck(position(), color);
}

QString GameController::timeoutText(chess::Outcome outcome)
{
    if (outcome == chess::Outcome::Ongoing)
        return {};
    if (outcome == chess::Outcome::Draw)
        return tr("Time is up — draw by insufficient mating material");
    const auto winner = outcome == chess::Outcome::WhiteWins ? chess::Color::White : chess::Color::Black;
    return tr("Time is up — %1 wins").arg(describeColor(winner));
}

QString GameController::statusText() const
{
#ifdef CINES_MULTIPLAYER
    if (remote_)
        return roomStatus_;
#endif
    switch (terminalReason_) {
    case chess::TerminalReason::Resignation:
        return tr("%1 resigned — %2 wins")
            .arg(describeColor(sideToMove()), describeColor(chess::opposite(sideToMove())));
    case chess::TerminalReason::DrawAgreement:
        return tr("Draw by agreement");
    case chess::TerminalReason::TimeoutDraw:
    case chess::TerminalReason::TimeForfeit:
        return timeoutText(outcome());
    case chess::TerminalReason::Checkmate:
        return tr("Checkmate — %1 wins").arg(describeColor(chess::opposite(sideToMove())));
    case chess::TerminalReason::Stalemate:
        return tr("Stalemate — draw");
    case chess::TerminalReason::FiftyMoveRule:
        return tr("Draw — fifty moves without a capture or a pawn move");
    case chess::TerminalReason::ThreefoldRepetition:
        return tr("Draw — the same position three times");
    case chess::TerminalReason::InsufficientMaterial:
        return tr("Draw — neither side can force mate");
    case chess::TerminalReason::None:
        break;
    }

    if (study_ && !game_.canRedo()) {
        const auto result = headers_.value(QStringLiteral("Result")).toString();
        if (result == QStringLiteral("1-0") || result == QStringLiteral("0-1")
            || result == QStringLiteral("1/2-1/2"))
            return tr("Recorded result — %1").arg(result);
    }
    if (computerTurn()) {
        return canRedo() ? tr("Reviewing game • Redo to continue") : tr("Computer is thinking…");
    }

    if (isInCheck(sideToMove())) {
        return tr("%1 to move — check").arg(describeColor(sideToMove()));
    }
    return tr("%1 to move").arg(describeColor(sideToMove()));
}

QString GameController::describeIllegalMove(chess::Square from, chess::Square to)
{
    return tr("%1 to %2 is not a legal move")
        .arg(QString::fromStdString(chess::toString(from)), QString::fromStdString(chess::toString(to)));
}

QString GameController::fen() const
{
    return QString::fromStdString(game_.fen());
}

QString GameController::pgn() const
{
    chess::pgn::Tags tags;
    if (finish_ != chess::TerminalReason::None || terminalReason_ == chess::TerminalReason::TimeForfeit
        || terminalReason_ == chess::TerminalReason::TimeoutDraw)
        tags.adjudication = outcome();
    if (options_.computer) {
        auto& name = *options_.computer == chess::Color::White ? tags.white : tags.black;
        name = computerName(options_);
    }
    // The date the game was copied, in PGN's own form. Anything more would
    // mean recording when the game started, which nothing else needs.
    tags.date = QDate::currentDate().toString(QStringLiteral("yyyy.MM.dd")).toStdString();
    chess::Game complete = game_;
    complete.goToPly(complete.history().size());
    if (study_) {
        const auto read = [this](const QString& key, std::string& field) {
            if (headers_.contains(key))
                field = headers_.value(key).toString().toStdString();
        };
        read(QStringLiteral("Event"), tags.event);
        read(QStringLiteral("Site"), tags.site);
        read(QStringLiteral("Date"), tags.date);
        read(QStringLiteral("Round"), tags.round);
        read(QStringLiteral("White"), tags.white);
        read(QStringLiteral("Black"), tags.black);
        const auto notes = headers_.value(QStringLiteral("Annotations")).toArray();
        for (const auto& note : notes)
            tags.annotations.push_back(note.toString().toStdString());
        const auto result = headers_.value(QStringLiteral("Result")).toString();
        if (result == QStringLiteral("1-0"))
            tags.adjudication = chess::Outcome::WhiteWins;
        if (result == QStringLiteral("0-1"))
            tags.adjudication = chess::Outcome::BlackWins;
        if (result == QStringLiteral("1/2-1/2"))
            tags.adjudication = chess::Outcome::Draw;
    }
    return QString::fromStdString(chess::pgn::serialise(complete, tags));
}

} // namespace cines

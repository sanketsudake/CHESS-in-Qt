#pragma once

#include "chess/Game.hpp"

#include <QFuture>
#include <QObject>
#include <QString>

#include <atomic>
#include <memory>
#include <optional>

namespace cines {

enum class Level { Beginner, Casual, Intermediate, Advanced };

struct MatchOptions {
    std::optional<chess::Color> computer;
    Level level = Level::Casual;
    QString stockfish;
    int seconds = 0;
    int increment = 0;
};

struct Suggestion {
    chess::Move move;
    bool usedFallback = false;
    int score = 0;
    int loss = 0;
};

struct AnalysisMove {
    chess::Color side;
    int number;
    QString played;
    QString best;
    chess::Move alternative;
    int whiteScore; // After the played move, in centipawns from White's side.
    int loss; // Relative to the best move from the same position.
};

struct Accuracy {
    void add(int loss);
    [[nodiscard]] std::optional<int> percent() const;

private:
    int moves_ = 0;
    double total_ = 0;
};

[[nodiscard]] QFuture<AnalysisMove> analyseGame(chess::Game game);

// Each request owns a snapshot of the game. A cancelled request can finish
// in the worker pool but can never change a newer position.
class Engine : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Engine() override;
    void search(const chess::Game& game, const MatchOptions& options,
        std::optional<chess::Move> compare = std::nullopt);
    void cancel();
    static QString installedStockfish();
    static QString preferredStockfish();

signals:
    void ready(const cines::Suggestion& suggestion);

private:
    std::shared_ptr<std::atomic_bool> request_;
};

} // namespace cines

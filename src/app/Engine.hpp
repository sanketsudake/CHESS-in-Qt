#pragma once

#include "chess/Game.hpp"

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
};

// Each request owns a snapshot of the game. A cancelled request can finish
// in the worker pool but can never change a newer position.
class Engine : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Engine() override;
    void search(const chess::Game& game, const MatchOptions& options);
    void cancel();
    static QString installedStockfish();

signals:
    void ready(const cines::Suggestion& suggestion);

private:
    std::shared_ptr<std::atomic_bool> request_;
};

} // namespace cines

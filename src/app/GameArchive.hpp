#pragma once

#include "Engine.hpp"
#include "MatchClock.hpp"

#include <QJsonObject>
#include <QUuid>

namespace cines {

struct SavedGame {
    QUuid id = QUuid::createUuid();
    chess::Game game;
    MatchOptions options;
    Times remaining{};
    QString result;
    bool study = false;
    chess::TerminalReason finish = chess::TerminalReason::None;
    QJsonObject headers;

    [[nodiscard]] chess::Outcome outcome() const;
    // Only for reading recorded moves. A live game still ends at the draw.
    [[nodiscard]] bool canReplayMove() const;
};

// Archive records contain moves, never a program path. Loading a record
// replays each legal move before it is allowed to replace a live game.
class GameArchive {
public:
    explicit GameArchive(QString path);
    [[nodiscard]] QList<QJsonObject> entries() const;
    bool save(const SavedGame& record);
    static bool clockExpired(const QJsonObject& entry);
    static chess::Outcome recordedOutcome(const QJsonObject& entry);
    static std::optional<SavedGame> decode(const QJsonObject& entry);

private:
    QString path_;
};
} // namespace cines

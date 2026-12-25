#pragma once

#include "chess/Types.hpp"

#include <QElapsedTimer>
#include <QString>

#include <array>
#include <optional>

namespace cines {

using Times = std::array<qint64, 2>;

// Derive the display from elapsed time. A late UI tick must never give a
// player extra time. Only commit a debit when the turn actually changes.
class MatchClock {
public:
    void reset(Times times, int increment);
    void start(chess::Color side);
    void stop();
    void completeTurn();
    [[nodiscard]] Times snapshot() const;
    [[nodiscard]] qint64 left(chess::Color side) const;
    [[nodiscard]] QString display(chess::Color side) const;

private:
    Times times_{};
    int increment_ = 0;
    std::optional<chess::Color> running_;
    QElapsedTimer elapsed_;
};
} // namespace cines

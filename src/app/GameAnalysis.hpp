#pragma once

#include "Theme.hpp"
#include "chess/Game.hpp"

class QWidget;

namespace cines {

// Opens a read-only copy of the recorded line. The original game, position
// and clock stay with the main window.
void showGameAnalysis(const chess::Game& game, const Theme& theme, bool flipped, QWidget* parent);

} // namespace cines

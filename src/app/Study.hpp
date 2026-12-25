#pragma once

#include "GameArchive.hpp"

namespace cines {

// Read one main line. The caller only replaces the current game on success.
std::optional<SavedGame> readPgn(const QString& text, QString& error);
QString openingName(const chess::Game& game);
} // namespace cines

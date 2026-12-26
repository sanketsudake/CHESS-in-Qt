#pragma once

#include "Study.hpp"
#include "Theme.hpp"

class QWidget;

namespace cines {
std::optional<SavedGame> editStudy(QWidget* parent, const Theme& theme, const QString& pgn, std::size_t ply);
std::optional<SavedGame> exploreOpenings(QWidget* parent, const Theme& theme, const chess::Game& game);
std::optional<QString> editPosition(QWidget* parent, const Theme& theme, const chess::Position& start);
} // namespace cines

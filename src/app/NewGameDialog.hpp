#pragma once

#include "Engine.hpp"

#include <optional>

class QWidget;
namespace cines {

std::optional<MatchOptions> chooseMatch(QWidget* parent, const MatchOptions& current);
QString levelName(Level level);

} // namespace cines

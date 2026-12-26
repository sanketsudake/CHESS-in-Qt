#pragma once

#include "GameArchive.hpp"

#include <vector>

namespace cines {

struct StudyLine {
    QString text;
    chess::Game game;
};

// Validate one game. Optionally collect playable side lines in document order.
std::optional<SavedGame> readPgn(
    const QString& text, QString& error, std::vector<StudyLine>* variations = nullptr);
struct Opening {
    QString eco;
    QString name;
    QString moves;
};
const QList<Opening>& openings();
QString playedLine(const chess::Game& game);
QString openingName(const chess::Game& game);
} // namespace cines

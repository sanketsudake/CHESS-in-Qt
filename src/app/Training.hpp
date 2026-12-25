#pragma once

#include "GameArchive.hpp"
#include "Theme.hpp"

#include <QDate>

class QWidget;

namespace cines {

struct Exercise {
    const char* fen;
    const char* solution;
};

const QList<Exercise>& exercises();
int dailyExercise(QDate day);

struct Record {
    int wins = 0;
    int losses = 0;
    int draws = 0;
    int localGames = 0;
};

Record statistics(const QList<QJsonObject>& games);
void showTraining(QWidget* parent, const Theme& theme);
void showStatistics(QWidget* parent, const GameArchive& archive);

} // namespace cines

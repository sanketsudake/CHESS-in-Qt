#pragma once

#include "GameArchive.hpp"
#include "Theme.hpp"

#include <QDate>

class QWidget;
class QSettings;

namespace cines {

struct Exercise {
    QByteArray fen;
    QByteArray solution;
    int rating = 0;
    QString theme = {};

    [[nodiscard]] int level() const
    {
        if (!rating)
            return solution.contains(' ') ? 1 : 0;
        return rating < 1300 ? 0 : rating < 1750 ? 1 : 2;
    }
};

const QList<Exercise>& exercises();
int dailyExercise(QDate day);
int practiceStreak(const QSettings& settings, QDate today);
void recordPractice(QSettings& settings, QDate day);
int practiceLevel(const QStringList& solved);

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

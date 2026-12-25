#pragma once

#include "Engine.hpp"

#include <QWidget>
class QLabel;
class QPushButton;

namespace cines {
class GameController;

class ReviewPanel : public QWidget {
public:
    explicit ReviewPanel(GameController& controller, QWidget* parent = nullptr);

private:
    void refresh();
    void analyse(bool previous);
    void describe(const Suggestion& result);

    GameController& controller_;
    Engine engine_;
    QLabel* opening_;
    QLabel* note_;
    QPushButton* hint_;
    QPushButton* review_;
    bool previous_ = false;
};
} // namespace cines

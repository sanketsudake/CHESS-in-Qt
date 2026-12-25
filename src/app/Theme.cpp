#include "Theme.hpp"

#include <QGuiApplication>
#include <QStyleHints>

namespace cines {

Theme Theme::light()
{
    return {
        QColor(238, 235, 215),
        QColor(106, 149, 133),
        QColor(255, 195, 83, 210),
        QColor(12, 47, 46, 115),
        QColor(221, 235, 90, 145),
        QColor(231, 76, 71, 218),
    };
}

Theme Theme::dark()
{
    return {
        QColor(171, 192, 203),
        QColor(85, 111, 137),
        QColor(255, 189, 76, 220),
        QColor(7, 24, 48, 143),
        QColor(181, 221, 106, 152),
        QColor(255, 100, 91, 220),
    };
}

Theme Theme::forScheme(Qt::ColorScheme scheme)
{
    // Unknown means the platform has no preference to report, which is not a
    // reason to guess dark.
    return scheme == Qt::ColorScheme::Dark ? dark() : light();
}

Theme themeFor(ThemeChoice choice)
{
    switch (choice) {
    case ThemeChoice::Light:
        return Theme::light();
    case ThemeChoice::Dark:
        return Theme::dark();
    case ThemeChoice::FollowSystem:
        break;
    }

    // In a test or a tool there may be no application object yet.
    if (QGuiApplication::instance() == nullptr) {
        return Theme::light();
    }
    return Theme::forScheme(QGuiApplication::styleHints()->colorScheme());
}

} // namespace cines

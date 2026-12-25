#include <QApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <gtest/gtest.h>

// The widget tests need a QApplication, which gtest_main does not create, so
// this binary provides its own entry point.
//
// The offscreen platform is set before QApplication is constructed so the
// tests run on a build agent with no display. Setting it here rather than in
// the CI workflow means the tests behave the same way locally.
int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    // Each test process gets its own puzzle progress and preferences.
    QTemporaryDir settings;
    if (!settings.isValid())
        return 1;
    QCoreApplication::setOrganizationName(QStringLiteral("CINES tests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());

    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

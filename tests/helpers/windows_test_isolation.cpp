// ctest keeps the tests away from the user's settings with XDG_CONFIG_HOME, which
// Windows ignores: there QSettings writes to the registry and QStandardPaths to AppData.
// Built into every test program on Windows, so it runs before any test.
#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace {

void isolateFromTheUser()
{
    QStandardPaths::setTestModeEnabled(true);
    QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (config.isEmpty()) config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QDir().mkpath(config);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config);
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(isolateFromTheUser)

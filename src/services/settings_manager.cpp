#include "settings_manager.h"
#ifdef MOBILE_BUILD
#include <QGuiApplication>
#else
#include <QApplication>
#endif
#include <QStandardPaths>

SettingsManager* SettingsManager::s_instance = nullptr;

SettingsManager* SettingsManager::instance()
{
    if (!s_instance) {
        s_instance = new SettingsManager();
    }
    return s_instance;
}

SettingsManager::SettingsManager(QObject* parent)
    : QObject(parent)
    // The native format, unless the tests move it away from the user's settings
    , m_settings(QSettings::defaultFormat(), QSettings::UserScope, "StreamChat", "StreamChat")
{
}

TimestampFormat SettingsManager::timestampFormat() const
{
    return static_cast<TimestampFormat>(m_settings.value("appearance/timestampFormat",
        static_cast<int>(TimestampFormat::Time24h)).toInt());
}

void SettingsManager::setTimestampFormat(TimestampFormat format)
{
    m_settings.setValue("appearance/timestampFormat", static_cast<int>(format));
    emit timestampFormatChanged(format);
    emit settingsChanged();
}

EmoteSize SettingsManager::emoteSize() const
{
    return static_cast<EmoteSize>(m_settings.value("appearance/emoteSize",
        static_cast<int>(EmoteSize::Medium)).toInt());
}

void SettingsManager::setEmoteSize(EmoteSize size)
{
    m_settings.setValue("appearance/emoteSize", static_cast<int>(size));
    emit emoteSizeChanged(size);
    emit settingsChanged();
}

int SettingsManager::emoteSizePixels() const
{
    switch (emoteSize()) {
        case EmoteSize::Small: return 18;
        case EmoteSize::Medium: return 28;
        case EmoteSize::Large: return 48;
    }
    return 28;
}

int SettingsManager::chatFontSize() const
{
    return qMax(1, m_settings.value("appearance/chatFontSize", 10).toInt());
}

void SettingsManager::setChatFontSize(int size)
{
    size = qMax(1, size);
    m_settings.setValue("appearance/chatFontSize", size);
    emit fontSizeChanged(size);
    emit settingsChanged();
}

bool SettingsManager::showBadges() const
{
    return m_settings.value("appearance/showBadges", true).toBool();
}

void SettingsManager::setShowBadges(bool show)
{
    m_settings.setValue("appearance/showBadges", show);
    emit settingsChanged();
}

bool SettingsManager::showDeletedMessages() const
{
    return m_settings.value("appearance/showDeletedMessages", true).toBool();
}

void SettingsManager::setShowDeletedMessages(bool show)
{
    m_settings.setValue("appearance/showDeletedMessages", show);
    emit settingsChanged();
}

PaneAccountIcon SettingsManager::paneAccountIcon() const
{
    return static_cast<PaneAccountIcon>(m_settings.value("appearance/paneAccountIcon",
        static_cast<int>(PaneAccountIcon::CombinedTabs)).toInt());
}

void SettingsManager::setPaneAccountIcon(PaneAccountIcon mode)
{
    m_settings.setValue("appearance/paneAccountIcon", static_cast<int>(mode));
    emit settingsChanged();
}

bool SettingsManager::showPaneLiveDot() const
{
    return m_settings.value("appearance/showPaneLiveDot", true).toBool();
}

void SettingsManager::setShowPaneLiveDot(bool show)
{
    m_settings.setValue("appearance/showPaneLiveDot", show);
    emit settingsChanged();
}

bool SettingsManager::showPaneViewers() const
{
    return m_settings.value("appearance/showPaneViewers", true).toBool();
}

void SettingsManager::setShowPaneViewers(bool show)
{
    m_settings.setValue("appearance/showPaneViewers", show);
    emit settingsChanged();
}

QFont SettingsManager::chatFont() const
{
#ifdef MOBILE_BUILD
    QFont defaultFont = QGuiApplication::font();
#else
    QFont defaultFont = QApplication::font();
#endif
    defaultFont.setPointSize(10);
    return m_settings.value("appearance/chatFont", defaultFont).value<QFont>();
}

void SettingsManager::setChatFont(const QFont& font)
{
    m_settings.setValue("appearance/chatFont", font);
    emit settingsChanged();
}

bool SettingsManager::tabCloseHides() const
{
    return m_settings.value("chat/tabCloseHides", true).toBool();
}

void SettingsManager::setTabCloseHides(bool hides)
{
    m_settings.setValue("chat/tabCloseHides", hides);
    emit settingsChanged();
}

bool SettingsManager::scrollOnNewMessage() const
{
    return m_settings.value("chat/scrollOnNewMessage", true).toBool();
}

void SettingsManager::setScrollOnNewMessage(bool scroll)
{
    m_settings.setValue("chat/scrollOnNewMessage", scroll);
    emit settingsChanged();
}

int SettingsManager::messageHistoryLimit() const
{
    return qMax(1, m_settings.value("chat/messageHistoryLimit", 500).toInt());
}

void SettingsManager::setMessageHistoryLimit(int limit)
{
    limit = qMax(1, limit);
    m_settings.setValue("chat/messageHistoryLimit", limit);
    emit settingsChanged();
}

bool SettingsManager::enableChatLogging() const
{
    return m_settings.value("chat/enableLogging", false).toBool();
}

void SettingsManager::setEnableChatLogging(bool enable)
{
    m_settings.setValue("chat/enableLogging", enable);
    emit settingsChanged();
}

QString SettingsManager::chatLogPath() const
{
    QString path = m_settings.value("chat/logPath").toString();
    if (path.isEmpty()) {
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs";
    }
    return path;
}

void SettingsManager::setChatLogPath(const QString& path)
{
    m_settings.setValue("chat/logPath", path);
    emit settingsChanged();
}

bool SettingsManager::enableRawLogging() const
{
    return m_settings.value("chat/enableRawLogging", false).toBool();
}

void SettingsManager::setEnableRawLogging(bool enable)
{
    m_settings.setValue("chat/enableRawLogging", enable);
    emit settingsChanged();
}

QString SettingsManager::rawLogPath() const
{
    QString path = m_settings.value("chat/rawLogPath").toString();
    if (path.isEmpty()) {
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/raw-logs";
    }
    return path;
}

void SettingsManager::setRawLogPath(const QString& path)
{
    m_settings.setValue("chat/rawLogPath", path);
    emit settingsChanged();
}

int SettingsManager::kickConnectionDelayMs() const
{
    return qMax(0, m_settings.value("connection/kickDelayMs", 1000).toInt());
}

void SettingsManager::setKickConnectionDelayMs(int ms)
{
    ms = qMax(0, ms);
    m_settings.setValue("connection/kickDelayMs", ms);
    emit settingsChanged();
}

int SettingsManager::twitchConnectionDelayMs() const
{
    return qMax(0, m_settings.value("connection/twitchDelayMs", 0).toInt());
}

void SettingsManager::setTwitchConnectionDelayMs(int ms)
{
    ms = qMax(0, ms);
    m_settings.setValue("connection/twitchDelayMs", ms);
    emit settingsChanged();
}

int SettingsManager::maxConcurrentConnections() const
{
    return qMax(1, m_settings.value("connection/maxConcurrent", 2).toInt());
}

void SettingsManager::setMaxConcurrentConnections(int count)
{
    count = qMax(1, count);
    m_settings.setValue("connection/maxConcurrent", count);
    emit settingsChanged();
}

QString SettingsManager::twitchClientId() const
{
    return m_settings.value("twitch/clientId", QString()).toString();
}

void SettingsManager::setTwitchClientId(const QString& clientId)
{
    m_settings.setValue("twitch/clientId", clientId);
    emit settingsChanged();
}

QString SettingsManager::twitchClientSecret() const
{
    return m_settings.value("twitch/clientSecret", QString()).toString();
}

void SettingsManager::setTwitchClientSecret(const QString& secret)
{
    m_settings.setValue("twitch/clientSecret", secret);
    emit settingsChanged();
}

QString SettingsManager::twitchVideoToken() const
{
    return m_settings.value("twitch/videoToken", QString()).toString();
}

void SettingsManager::setTwitchVideoToken(const QString& token)
{
    m_settings.setValue("twitch/videoToken", token);
    emit settingsChanged();
}

int SettingsManager::videoBuffer() const
{
    return qBound(1, m_settings.value("player/buffer", 3).toInt(), 20);
}

void SettingsManager::setVideoBuffer(int seconds)
{
    m_settings.setValue("player/buffer", seconds);
    emit settingsChanged();
}

QByteArray SettingsManager::windowGeometry() const
{
    return m_settings.value("window/geometry").toByteArray();
}

void SettingsManager::setWindowGeometry(const QByteArray& geometry)
{
    m_settings.setValue("window/geometry", geometry);
}

QByteArray SettingsManager::windowState() const
{
    return m_settings.value("window/state").toByteArray();
}

void SettingsManager::setWindowState(const QByteArray& state)
{
    m_settings.setValue("window/state", state);
}

QByteArray SettingsManager::mainSplitterState() const
{
    return m_settings.value("window/mainSplitter").toByteArray();
}

void SettingsManager::setMainSplitterState(const QByteArray& state)
{
    m_settings.setValue("window/mainSplitter", state);
}

QByteArray SettingsManager::sidebarSplitterState() const
{
    return m_settings.value("window/sidebarSplitter").toByteArray();
}

void SettingsManager::setSidebarSplitterState(const QByteArray& state)
{
    m_settings.setValue("window/sidebarSplitter", state);
}

QByteArray SettingsManager::splitLayoutData() const
{
    return m_settings.value("split/layout").toByteArray();
}

void SettingsManager::setSplitLayoutData(const QByteArray& data)
{
    m_settings.setValue("split/layout", data);
}

int SettingsManager::sidebarState() const
{
    return m_settings.value("window/sidebarState", 0).toInt();
}

void SettingsManager::setSidebarState(int state)
{
    m_settings.setValue("window/sidebarState", state);
}

int SettingsManager::channelFilter() const
{
    return m_settings.value("window/channelFilter", 0).toInt();
}

void SettingsManager::setChannelFilter(int filter)
{
    m_settings.setValue("window/channelFilter", filter);
}

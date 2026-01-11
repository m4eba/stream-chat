#ifndef SETTINGS_MANAGER_H
#define SETTINGS_MANAGER_H

#include <QObject>
#include <QSettings>
#include <QFont>

enum class TimestampFormat {
    None,
    Time12h,
    Time24h,
    Relative
};

enum class EmoteSize {
    Small,   // 18px
    Medium,  // 28px
    Large    // 48px
};

class SettingsManager : public QObject {
    Q_OBJECT

public:
    static SettingsManager* instance();

    // Appearance
    bool isDarkMode() const;
    void setDarkMode(bool dark);

    TimestampFormat timestampFormat() const;
    void setTimestampFormat(TimestampFormat format);

    EmoteSize emoteSize() const;
    void setEmoteSize(EmoteSize size);
    int emoteSizePixels() const;

    bool showBadges() const;
    void setShowBadges(bool show);

    bool showDeletedMessages() const;
    void setShowDeletedMessages(bool show);

    bool compactMode() const;
    void setCompactMode(bool compact);

    QFont chatFont() const;
    void setChatFont(const QFont& font);

    // Chat behavior
    bool scrollOnNewMessage() const;
    void setScrollOnNewMessage(bool scroll);

    int messageHistoryLimit() const;
    void setMessageHistoryLimit(int limit);

    bool enableChatLogging() const;
    void setEnableChatLogging(bool enable);

    QString chatLogPath() const;
    void setChatLogPath(const QString& path);

    // Twitch settings
    QString twitchClientId() const;
    void setTwitchClientId(const QString& clientId);

    QString twitchClientSecret() const;
    void setTwitchClientSecret(const QString& secret);

    // Twitch video settings (OAuth token for ad-free viewing)
    // To obtain: Open browser DevTools -> Application -> Cookies -> twitch.tv -> auth-token
    QString twitchVideoToken() const;
    void setTwitchVideoToken(const QString& token);

    // Window state
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);

    QByteArray windowState() const;
    void setWindowState(const QByteArray& state);

    // Splitter states
    QByteArray mainSplitterState() const;
    void setMainSplitterState(const QByteArray& state);

    QByteArray sidebarSplitterState() const;
    void setSidebarSplitterState(const QByteArray& state);

signals:
    void settingsChanged();
    void darkModeChanged(bool dark);
    void timestampFormatChanged(TimestampFormat format);
    void emoteSizeChanged(EmoteSize size);

private:
    explicit SettingsManager(QObject* parent = nullptr);
    static SettingsManager* s_instance;
    QSettings m_settings;
};

#endif // SETTINGS_MANAGER_H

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

// When a chat's header shows the picture of the account it uses
enum class PaneAccountIcon {
    CombinedTabs,  // Only in tabs with several chats or players
    Always,
    Never
};

class SettingsManager : public QObject {
    Q_OBJECT

public:
    static SettingsManager* instance();

    // Appearance
    TimestampFormat timestampFormat() const;
    void setTimestampFormat(TimestampFormat format);

    EmoteSize emoteSize() const;
    void setEmoteSize(EmoteSize size);
    int emoteSizePixels() const;

    int chatFontSize() const;
    void setChatFontSize(int size);

    bool showBadges() const;
    void setShowBadges(bool show);

    bool showDeletedMessages() const;
    void setShowDeletedMessages(bool show);

    PaneAccountIcon paneAccountIcon() const;
    void setPaneAccountIcon(PaneAccountIcon mode);

    bool showPaneLiveDot() const;
    void setShowPaneLiveDot(bool show);

    bool showPaneViewers() const;
    void setShowPaneViewers(bool show);

    QFont chatFont() const;
    void setChatFont(const QFont& font);

    // Chat behavior
    bool tabCloseHides() const;
    void setTabCloseHides(bool hides);

    bool scrollOnNewMessage() const;
    void setScrollOnNewMessage(bool scroll);

    int messageHistoryLimit() const;
    void setMessageHistoryLimit(int limit);

    bool enableChatLogging() const;
    void setEnableChatLogging(bool enable);

    QString chatLogPath() const;
    void setChatLogPath(const QString& path);

    bool enableRawLogging() const;
    void setEnableRawLogging(bool enable);

    QString rawLogPath() const;
    void setRawLogPath(const QString& path);

    // Connection rate limiting
    int kickConnectionDelayMs() const;
    void setKickConnectionDelayMs(int ms);
    int twitchConnectionDelayMs() const;
    void setTwitchConnectionDelayMs(int ms);
    int maxConcurrentConnections() const;
    void setMaxConcurrentConnections(int count);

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

    // Split layout
    QByteArray splitLayoutData() const;
    void setSplitLayoutData(const QByteArray& data);

    // Sidebar state
    int sidebarState() const;
    void setSidebarState(int state);
    int channelFilter() const;
    void setChannelFilter(int filter);

signals:
    void settingsChanged();
    void timestampFormatChanged(TimestampFormat format);
    void emoteSizeChanged(EmoteSize size);
    void fontSizeChanged(int size);

private:
    explicit SettingsManager(QObject* parent = nullptr);
    static SettingsManager* s_instance;
    QSettings m_settings;
};

#endif // SETTINGS_MANAGER_H

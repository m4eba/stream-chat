#ifndef SETTINGS_MANAGER_H
#define SETTINGS_MANAGER_H

#include <QObject>
#include <QSettings>
#include <QColor>
#include <QFont>
#include "core/models/channel_key.h"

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

// What a player shows of a stream's speech
enum class CaptionMode {
    Off,
    Original,
    Translation,
    Both
};

enum class CaptionSize {
    Normal,
    Small,
    Large
};

// Whether only what sounds like speech is recognized
enum class SpeechDetectionMode {
    Automatic,  // Unless there is speech that the detection misses
    On,
    Off  // For noisy streams
};

enum class TranslationBackend {
    OpenAiApi,
    ClaudeApi,
    CodexCli,
    ClaudeCodeCli,
    Local,
    Whisper  // The speech model itself, only what is said in streams and only to English
};

enum class ReplaySource {
    Platform,
    LocalLogs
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
    int videoBuffer() const;  // Seconds of video that players keep in reserve
    void setVideoBuffer(int seconds);

    // Captions, in settings_manager_language.cpp
    CaptionMode captionMode() const;  // Of new players
    void setCaptionMode(CaptionMode mode);
    CaptionSize captionSize() const;
    void setCaptionSize(CaptionSize size);
    double captionLinger() const;  // Seconds that captions stay after they were said
    void setCaptionLinger(double seconds);
    QColor captionColor() const;
    void setCaptionColor(const QColor& color);
    QColor captionTranslationColor() const;
    void setCaptionTranslationColor(const QColor& color);
    QColor captionBackground() const;
    void setCaptionBackground(const QColor& color);
    // Of the background, in percent
    int captionOpacity() const;
    void setCaptionOpacity(int percent);

    QString speechModel() const;  // Name in LocalModel::speechModels()
    void setSpeechModel(const QString& name);
    QString speechLanguage() const;  // Language code, or "auto"
    void setSpeechLanguage(const QString& code);
    SpeechDetectionMode speechDetection() const;
    void setSpeechDetection(SpeechDetectionMode mode);
    // Those of a channel are the same until others are chosen for it
    QString speechLanguage(PlatformType platform, const QString& channelName) const;  // Maybe several, "en,ja"
    void setSpeechLanguage(PlatformType platform, const QString& channelName, const QString& codes);
    SpeechDetectionMode speechDetection(PlatformType platform, const QString& channelName) const;
    void setSpeechDetection(PlatformType platform, const QString& channelName, SpeechDetectionMode mode);
    // Whether Automatic last found out that the detection doesn't work there
    bool missesSpeech(PlatformType platform, const QString& channelName) const;
    void setMissesSpeech(PlatformType platform, const QString& channelName, bool misses);
    bool speechUsesGpu() const;
    void setSpeechUsesGpu(bool gpu);
    bool speechStreaming() const;  // Show words while somebody speaks, not only finished phrases
    void setSpeechStreaming(bool streaming);
    bool speakerColors() const;  // Tell the speakers apart, which needs a GPU and LocalModel::speakers()
    void setSpeakerColors(bool enable);

    // Translation, in settings_manager_language.cpp
    TranslationBackend translationBackend() const;
    void setTranslationBackend(TranslationBackend backend);
    QString translationLanguage() const;  // English name of the language
    void setTranslationLanguage(const QString& language);
    static QString translationBackendName(TranslationBackend backend);  // Also for the translation server
    QString translationModel(TranslationBackend backend) const;
    void setTranslationModel(TranslationBackend backend, const QString& model);
    QStringList suggestedTranslationModels(TranslationBackend backend) const;  // The default is first
    void setSuggestedTranslationModels(TranslationBackend backend, const QStringList& models);
    QString translationApiKey(TranslationBackend backend) const;
    void setTranslationApiKey(TranslationBackend backend, const QString& key);
    // Environment variable with the key if the settings have none. Empty for services without keys
    static QByteArray translationKeyVariable(TranslationBackend backend);
    bool translationUsesGpu() const;  // For the local one
    void setTranslationUsesGpu(bool gpu);

    // By name, because a channel's id can change when the chat connects
    bool translatesChat(PlatformType platform, const QString& channelName) const;
    void setTranslatesChat(PlatformType platform, const QString& channelName, bool translate);
    // Whether messages that are written in this chat are translated before they are sent
    bool translatesInput(PlatformType platform, const QString& channelName) const;
    void setTranslatesInput(PlatformType platform, const QString& channelName, bool translate);
    QString inputLanguage(PlatformType platform, const QString& channelName) const;  // Name. Empty: that of the stream
    void setInputLanguage(PlatformType platform, const QString& channelName, const QString& language);

    static QStringList languageCodes();  // Common languages that the models know
    static QStringList languageNames();  // Sorted
    static QString languageName(const QString& code);  // Empty if there is no such language

    bool enableTranscriptLogging() const;
    void setEnableTranscriptLogging(bool enable);
    QString transcriptLogPath() const;
    void setTranscriptLogPath(const QString& path);

    // Chat of VODs
    ReplaySource replaySource() const;
    void setReplaySource(ReplaySource source);
    double replayOffset(PlatformType platform, const QString& channelName) const;  // Seconds that it is shown later
    void setReplayOffset(PlatformType platform, const QString& channelName, double seconds);
    bool showsVodGrid() const;  // Or a list
    void setShowsVodGrid(bool grid);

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
    void chatTranslationToggled(PlatformType platform, const QString& channelName);
    void inputTranslationChanged(PlatformType platform, const QString& channelName);
    void speechSettingsChanged(PlatformType platform, const QString& channelName);

private:
    explicit SettingsManager(QObject* parent = nullptr);
    static SettingsManager* s_instance;
    QSettings m_settings;
};

#endif // SETTINGS_MANAGER_H

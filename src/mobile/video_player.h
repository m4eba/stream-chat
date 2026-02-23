#ifndef VIDEO_PLAYER_H
#define VIDEO_PLAYER_H

#include <QObject>
#include <QQmlEngine>
#include <QUrl>

#ifdef HAVE_MULTIMEDIA
#include <QMediaPlayer>
#include <QVideoSink>
#endif

#include "services/chat_connection_manager.h"
#include "providers/twitch/twitch_video_api.h"
#include "providers/kick/kick_video_api.h"

#ifdef Q_OS_ANDROID
class ExoPlayerBridge;
#endif

/**
 * Video player wrapper for QML on mobile.
 * Handles HLS stream playback with automatic quality selection.
 */
class VideoPlayer : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QObject* videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(int exoPlayerId READ exoPlayerId NOTIFY exoPlayerIdChanged)

public:
    explicit VideoPlayer(QObject* parent = nullptr);
    ~VideoPlayer() override;

    QString source() const { return m_source; }
    void setSource(const QString& url);

    bool isPlaying() const;
    bool isMuted() const;
    void setMuted(bool muted);
    float volume() const;
    void setVolume(float vol);
    QString error() const { return m_error; }

    QObject* videoSink() const;
    void setVideoSink(QObject* sink);

    int exoPlayerId() const {
#ifdef Q_OS_ANDROID
        return m_exoPlayerId;
#else
        return -1;
#endif
    }

    // Play a stream by channel
    Q_INVOKABLE void playChannel(const QString& platform, const QString& channelId);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();

    // Picture-in-Picture
    Q_INVOKABLE void enterPiP();
    Q_INVOKABLE void exitPiP();
    Q_INVOKABLE bool isPiPSupported() const;

    // Floating window (multiple windows supported)
    Q_INVOKABLE bool createFloatingWindow(int width = 0, int height = 0);
    Q_INVOKABLE void removeFloatingWindow();
    Q_INVOKABLE bool hasOverlayPermission() const;
    Q_INVOKABLE void requestOverlayPermission();

    // Background audio playback
    Q_INVOKABLE void startBackgroundAudio();
    Q_INVOKABLE void stopBackgroundAudio();

    // Set video position/size for embedded view
    Q_INVOKABLE void setVideoRect(int x, int y, int width, int height);

signals:
    void sourceChanged();
    void playingChanged();
    void mutedChanged();
    void volumeChanged();
    void errorChanged();
    void videoSinkChanged();
    void exoPlayerIdChanged();
    void pipModeChanged(bool inPiP);

private slots:
    void onStreamUrlReady(const QString& url);
    void onStreamError(const QString& error);

#ifdef HAVE_MULTIMEDIA
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onPlayerError(QMediaPlayer::Error error, const QString& errorString);
#endif

private:
    void fetchStreamUrl(const QString& platform, const QString& channelId);

    QString m_source;
    QString m_error;
    QString m_pendingPlatform;
    QString m_pendingChannelId;
    bool m_autoPlay = true;

    TwitchVideoApi* m_twitchApi = nullptr;
    KickVideoApi* m_kickApi = nullptr;

#ifdef HAVE_MULTIMEDIA
    QMediaPlayer* m_player = nullptr;
    QVideoSink* m_videoSink = nullptr;
#endif

#ifdef Q_OS_ANDROID
    int m_exoPlayerId = -1;
    bool m_exoPlaying = false;
    bool m_muted = false;
    float m_volumeBeforeMute = 1.0f;
#endif
};

#endif // VIDEO_PLAYER_H

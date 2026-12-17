#include "video_player.h"
#include "core/logging.h"

#ifdef HAVE_MULTIMEDIA
#include <QAudioOutput>
#endif

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#include "exo_player_bridge.h"
#endif

VideoPlayer::VideoPlayer(QObject* parent)
    : QObject(parent)
{
#ifdef Q_OS_ANDROID
    // Use ExoPlayer on Android for HLS support
    m_exoPlayerId = ExoPlayerBridge::instance()->createPlayer();
    qDebug() << "[VideoPlayer] Created ExoPlayer with ID:" << m_exoPlayerId;
    emit exoPlayerIdChanged();

    connect(ExoPlayerBridge::instance(), &ExoPlayerBridge::playerStateChanged,
            this, [this](int playerId, int state) {
        if (playerId != m_exoPlayerId) return;
        // State: 1=Idle, 2=Buffering, 3=Ready, 4=Ended
        bool wasPlaying = m_exoPlaying;
        m_exoPlaying = (state == 3); // Ready state
        qDebug() << "[VideoPlayer] State changed:" << state << "wasPlaying:" << wasPlaying << "nowPlaying:" << m_exoPlaying;
        if (wasPlaying != m_exoPlaying) {
            qDebug() << "[VideoPlayer] Emitting playingChanged signal";
            emit playingChanged();
        }
    });

    connect(ExoPlayerBridge::instance(), &ExoPlayerBridge::playerError,
            this, [this](int playerId, const QString& error) {
        if (playerId != m_exoPlayerId) return;
        m_error = error;
        emit errorChanged();
    });
#elif defined(HAVE_MULTIMEDIA)
    m_player = new QMediaPlayer(this);

    QAudioOutput* audioOutput = new QAudioOutput(this);
    m_player->setAudioOutput(audioOutput);

    connect(m_player, &QMediaPlayer::mediaStatusChanged,
            this, &VideoPlayer::onMediaStatusChanged);
    connect(m_player, &QMediaPlayer::errorOccurred,
            this, &VideoPlayer::onPlayerError);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this]() {
        emit playingChanged();
    });
#endif

    // Initialize video APIs
    m_twitchApi = new TwitchVideoApi(this);
    m_kickApi = new KickVideoApi(this);

    connect(m_twitchApi, &TwitchVideoApi::streamPlaylistReceived,
            this, [this](const QString& channelName, const QList<StreamQuality>& qualities) {
        Q_UNUSED(channelName)
        if (!qualities.isEmpty()) {
            // Pick best quality (first one is usually source/best)
            QString url = qualities.first().url;
            qDebug() <<("Got Twitch stream URL: " + url);
            onStreamUrlReady(url);
        } else {
            onStreamError("No stream qualities available");
        }
    });

    connect(m_twitchApi, &TwitchVideoApi::errorOccurred,
            this, [this](const QString& error) {
        qDebug() << "[VideoPlayer] Twitch API error:" << error;
        onStreamError(error);
    });

    connect(m_kickApi, &KickVideoApi::streamPlaylistReceived,
            this, [this](const QString& channelName, const QList<StreamQuality>& qualities) {
        Q_UNUSED(channelName)
        if (!qualities.isEmpty()) {
            QString url = qualities.first().url;
            qDebug() <<("Got Kick stream URL: " + url);
            onStreamUrlReady(url);
        } else {
            onStreamError("No stream qualities available");
        }
    });

    connect(m_kickApi, &KickVideoApi::errorOccurred,
            this, &VideoPlayer::onStreamError);
}

VideoPlayer::~VideoPlayer()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->destroyPlayer(m_exoPlayerId);
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player) {
        m_player->stop();
    }
#endif
}

void VideoPlayer::setSource(const QString& url)
{
    if (m_source != url) {
        m_source = url;
        emit sourceChanged();

#ifdef Q_OS_ANDROID
        if (!url.isEmpty() && m_exoPlayerId >= 0) {
            qDebug() << "[VideoPlayer] Playing with ExoPlayer:" << url;
            QString title = m_pendingChannelId.isEmpty() ? "Stream" : m_pendingChannelId;
            ExoPlayerBridge::instance()->play(m_exoPlayerId, url, title);
        } else if (m_exoPlayerId >= 0) {
            ExoPlayerBridge::instance()->stop(m_exoPlayerId);
        }
#elif defined(HAVE_MULTIMEDIA)
        if (!url.isEmpty()) {
            qDebug() << "[VideoPlayer] setSource:" << url;
            m_player->setSource(QUrl(url));
            if (m_autoPlay) {
                qDebug() << "[VideoPlayer] auto-playing";
                m_player->play();
            }
        } else {
            m_player->stop();
            m_player->setSource(QUrl());
        }
#endif
    }
}

bool VideoPlayer::isPlaying() const
{
#ifdef Q_OS_ANDROID
    return m_exoPlaying;
#elif defined(HAVE_MULTIMEDIA)
    return m_player && m_player->playbackState() == QMediaPlayer::PlayingState;
#else
    return false;
#endif
}

bool VideoPlayer::isMuted() const
{
#ifdef Q_OS_ANDROID
    return m_muted;
#elif defined(HAVE_MULTIMEDIA)
    return m_player && m_player->audioOutput() && m_player->audioOutput()->isMuted();
#else
    return false;
#endif
}

void VideoPlayer::setMuted(bool muted)
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        if (muted && !m_muted) {
            // Store current volume before muting
            m_volumeBeforeMute = 1.0f;  // ExoPlayer doesn't have getVolume, assume 1.0
            ExoPlayerBridge::instance()->setVolume(m_exoPlayerId, 0.0f);
        } else if (!muted && m_muted) {
            // Restore volume
            ExoPlayerBridge::instance()->setVolume(m_exoPlayerId, m_volumeBeforeMute);
        }
        m_muted = muted;
        emit mutedChanged();
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player && m_player->audioOutput()) {
        m_player->audioOutput()->setMuted(muted);
        emit mutedChanged();
    }
#else
    Q_UNUSED(muted)
#endif
}

float VideoPlayer::volume() const
{
#ifdef HAVE_MULTIMEDIA
    if (m_player && m_player->audioOutput()) {
        return m_player->audioOutput()->volume();
    }
#endif
    return 1.0f;
}

void VideoPlayer::setVolume(float vol)
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->setVolume(m_exoPlayerId, vol);
        emit volumeChanged();
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player && m_player->audioOutput()) {
        m_player->audioOutput()->setVolume(vol);
        emit volumeChanged();
    }
#else
    Q_UNUSED(vol)
#endif
}

QObject* VideoPlayer::videoSink() const
{
#ifdef HAVE_MULTIMEDIA
    return m_videoSink;
#else
    return nullptr;
#endif
}

void VideoPlayer::setVideoSink(QObject* sink)
{
#ifdef HAVE_MULTIMEDIA
    QVideoSink* videoSink = qobject_cast<QVideoSink*>(sink);
    if (m_videoSink != videoSink) {
        m_videoSink = videoSink;
        if (m_player) {
            m_player->setVideoSink(m_videoSink);
        }
        emit videoSinkChanged();
    }
#else
    Q_UNUSED(sink)
#endif
}

void VideoPlayer::playChannel(const QString& platform, const QString& channelId)
{
    m_pendingPlatform = platform;
    m_pendingChannelId = channelId;
    fetchStreamUrl(platform, channelId);
}

void VideoPlayer::play()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->resume(m_exoPlayerId);
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player) {
        m_player->play();
    }
#endif
}

void VideoPlayer::pause()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->pause(m_exoPlayerId);
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player) {
        m_player->pause();
    }
#endif
}

void VideoPlayer::stop()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->stop(m_exoPlayerId);
    }
#elif defined(HAVE_MULTIMEDIA)
    if (m_player) {
        m_player->stop();
    }
#endif
    m_source.clear();
    emit sourceChanged();
}

void VideoPlayer::enterPiP()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        if (ExoPlayerBridge::instance()->enterPiP(m_exoPlayerId)) {
            emit pipModeChanged(true);
        }
    }
#endif
}

void VideoPlayer::exitPiP()
{
#ifdef Q_OS_ANDROID
    // PiP exits automatically when user expands or closes
    emit pipModeChanged(false);
#endif
}

bool VideoPlayer::isPiPSupported() const
{
#ifdef Q_OS_ANDROID
    jint sdkVersion = QJniObject::callStaticMethod<jint>(
        "android/os/Build$VERSION",
        "SDK_INT",
        "()I");
    return sdkVersion >= 26;
#else
    return false;
#endif
}

bool VideoPlayer::createFloatingWindow(int width, int height)
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        return ExoPlayerBridge::instance()->createFloatingWindow(m_exoPlayerId, width, height);
    }
#else
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
    return false;
}

void VideoPlayer::removeFloatingWindow()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->removeFloatingWindow(m_exoPlayerId);
    }
#endif
}

bool VideoPlayer::hasOverlayPermission() const
{
#ifdef Q_OS_ANDROID
    return ExoPlayerBridge::instance()->hasOverlayPermission();
#else
    return false;
#endif
}

void VideoPlayer::requestOverlayPermission()
{
#ifdef Q_OS_ANDROID
    ExoPlayerBridge::instance()->requestOverlayPermission();
#endif
}

void VideoPlayer::startBackgroundAudio()
{
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        ExoPlayerBridge::instance()->startBackgroundAudio(m_exoPlayerId);
    }
#endif
}

void VideoPlayer::stopBackgroundAudio()
{
#ifdef Q_OS_ANDROID
    ExoPlayerBridge::instance()->stopBackgroundAudio();
#endif
}

void VideoPlayer::setVideoRect(int x, int y, int width, int height)
{
    qDebug() << "[VideoPlayer] setVideoRect called:" << x << y << width << height;
#ifdef Q_OS_ANDROID
    if (m_exoPlayerId >= 0) {
        qDebug() << "[VideoPlayer] Updating embedded view position";
        ExoPlayerBridge::instance()->updateEmbeddedView(m_exoPlayerId, x, y, width, height);
    }
#else
    Q_UNUSED(x)
    Q_UNUSED(y)
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
}

void VideoPlayer::fetchStreamUrl(const QString& platform, const QString& channelId)
{
    m_error.clear();
    emit errorChanged();

    qDebug() <<("Fetching stream URL for " + platform + "/" + channelId);

    if (platform.toLower() == "twitch") {
        m_twitchApi->getStreamPlaylist(channelId);
    } else if (platform.toLower() == "kick") {
        m_kickApi->getStreamPlaylist(channelId);
    } else {
        m_error = "Unsupported platform: " + platform;
        emit errorChanged();
    }
}

void VideoPlayer::onStreamUrlReady(const QString& url)
{
    m_error.clear();
    emit errorChanged();
    setSource(url);
    // Video rendering is now handled by VideoTextureItem in QML
    // which uses OpenGL to render ExoPlayer's SurfaceTexture directly
}

void VideoPlayer::onStreamError(const QString& error)
{
    qDebug() << "[VideoPlayer] onStreamError:" << error;
    m_error = error;
    emit errorChanged();
}

#ifdef HAVE_MULTIMEDIA
void VideoPlayer::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    qDebug() << "[VideoPlayer] Media status changed:" << status;
    switch (status) {
    case QMediaPlayer::InvalidMedia:
        qDebug() << "[VideoPlayer] InvalidMedia - source was:" << m_source;
        m_error = "Invalid media format";
        emit errorChanged();
        break;
    case QMediaPlayer::NoMedia:
        m_error.clear();
        emit errorChanged();
        break;
    case QMediaPlayer::LoadedMedia:
        qDebug() << "[VideoPlayer] Media loaded successfully";
        break;
    case QMediaPlayer::BufferingMedia:
        qDebug() << "[VideoPlayer] Buffering...";
        break;
    case QMediaPlayer::BufferedMedia:
        qDebug() << "[VideoPlayer] Buffered, ready to play";
        break;
    default:
        break;
    }
}

void VideoPlayer::onPlayerError(QMediaPlayer::Error error, const QString& errorString)
{
    qDebug() << "[VideoPlayer] Player error:" << error << "-" << errorString;
    m_error = errorString;
    emit errorChanged();
}
#endif

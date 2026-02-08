#include "video_player.h"
#include "core/logging.h"

#ifdef HAVE_MULTIMEDIA
#include <QAudioOutput>
#endif

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#endif

VideoPlayer::VideoPlayer(QObject* parent)
    : QObject(parent)
{
#ifdef HAVE_MULTIMEDIA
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
}

VideoPlayer::~VideoPlayer()
{
#ifdef HAVE_MULTIMEDIA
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

#ifdef HAVE_MULTIMEDIA
        if (!url.isEmpty()) {
            m_player->setSource(QUrl(url));
            if (m_autoPlay) {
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
#ifdef HAVE_MULTIMEDIA
    return m_player && m_player->playbackState() == QMediaPlayer::PlayingState;
#else
    return false;
#endif
}

bool VideoPlayer::isMuted() const
{
#ifdef HAVE_MULTIMEDIA
    return m_player && m_player->audioOutput() && m_player->audioOutput()->isMuted();
#else
    return false;
#endif
}

void VideoPlayer::setMuted(bool muted)
{
#ifdef HAVE_MULTIMEDIA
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
#ifdef HAVE_MULTIMEDIA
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
#ifdef HAVE_MULTIMEDIA
    if (m_player) {
        m_player->play();
    }
#endif
}

void VideoPlayer::pause()
{
#ifdef HAVE_MULTIMEDIA
    if (m_player) {
        m_player->pause();
    }
#endif
}

void VideoPlayer::stop()
{
#ifdef HAVE_MULTIMEDIA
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
    QJniObject activity = QJniObject::callStaticObjectMethod(
        "org/qtproject/qt/android/QtNative",
        "activity",
        "()Landroid/app/Activity;");

    if (activity.isValid()) {
        // Check if PiP is supported (API 26+)
        jint sdkVersion = QJniObject::callStaticMethod<jint>(
            "android/os/Build$VERSION",
            "SDK_INT",
            "()I");

        if (sdkVersion >= 26) {
            // Create PiP params
            QJniObject builder("android/app/PictureInPictureParams$Builder");
            QJniObject rational("android/util/Rational", "(II)V", 16, 9);
            builder.callObjectMethod("setAspectRatio",
                "(Landroid/util/Rational;)Landroid/app/PictureInPictureParams$Builder;",
                rational.object());

            QJniObject params = builder.callObjectMethod("build",
                "()Landroid/app/PictureInPictureParams;");

            activity.callMethod<jboolean>("enterPictureInPictureMode",
                "(Landroid/app/PictureInPictureParams;)Z",
                params.object());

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

void VideoPlayer::fetchStreamUrl(const QString& platform, const QString& channelId)
{
    // TODO: Implement stream URL fetching using TwitchVideoApi/KickVideoApi
    // For now, emit error
    m_error = "Stream playback not yet implemented";
    emit errorChanged();
}

void VideoPlayer::onStreamUrlReady(const QString& url)
{
    m_error.clear();
    emit errorChanged();
    setSource(url);
}

void VideoPlayer::onStreamError(const QString& error)
{
    m_error = error;
    emit errorChanged();
}

#ifdef HAVE_MULTIMEDIA
void VideoPlayer::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    switch (status) {
    case QMediaPlayer::InvalidMedia:
        m_error = "Invalid media";
        emit errorChanged();
        break;
    case QMediaPlayer::NoMedia:
        m_error.clear();
        emit errorChanged();
        break;
    default:
        break;
    }
}

void VideoPlayer::onPlayerError(QMediaPlayer::Error error, const QString& errorString)
{
    Q_UNUSED(error)
    m_error = errorString;
    emit errorChanged();
}
#endif

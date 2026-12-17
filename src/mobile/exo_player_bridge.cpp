#include "exo_player_bridge.h"
#include <QDebug>
#include <QGuiApplication>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QJniEnvironment>
#include <QCoreApplication>
#endif

static ExoPlayerBridge* s_instance = nullptr;

// JNI callbacks (called from Java)
#ifdef Q_OS_ANDROID
extern "C" {

JNIEXPORT void JNICALL
Java_com_streamchat_app_StreamPlayerManager_onPlayerStateChanged(
    JNIEnv* env, jclass clazz, jint playerId, jint state)
{
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (s_instance) {
        QMetaObject::invokeMethod(s_instance, "onStateChanged",
            Qt::QueuedConnection,
            Q_ARG(int, playerId),
            Q_ARG(int, state));
    }
}

JNIEXPORT void JNICALL
Java_com_streamchat_app_StreamPlayerManager_onPlayerError(
    JNIEnv* env, jclass clazz, jint playerId, jstring error)
{
    Q_UNUSED(clazz)
    if (s_instance) {
        const char* errorStr = env->GetStringUTFChars(error, nullptr);
        QString errorMsg = QString::fromUtf8(errorStr);
        env->ReleaseStringUTFChars(error, errorStr);

        QMetaObject::invokeMethod(s_instance, "onError",
            Qt::QueuedConnection,
            Q_ARG(int, playerId),
            Q_ARG(QString, errorMsg));
    }
}

JNIEXPORT void JNICALL
Java_com_streamchat_app_StreamPlayerManager_onPlayerProgress(
    JNIEnv* env, jclass clazz, jint playerId, jlong position, jlong duration)
{
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (s_instance) {
        QMetaObject::invokeMethod(s_instance, "onProgress",
            Qt::QueuedConnection,
            Q_ARG(int, playerId),
            Q_ARG(qint64, position),
            Q_ARG(qint64, duration));
    }
}

JNIEXPORT void JNICALL
Java_com_streamchat_app_StreamPlayerManager_onFrameAvailable(
    JNIEnv* env, jclass clazz, jint playerId)
{
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (s_instance) {
        QMetaObject::invokeMethod(s_instance, "onFrameAvailable",
            Qt::QueuedConnection,
            Q_ARG(int, playerId));
    }
}

JNIEXPORT void JNICALL
Java_com_streamchat_app_ExoTextureProvider_onFrameAvailable(
    JNIEnv* env, jclass clazz, jint playerId)
{
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (s_instance) {
        QMetaObject::invokeMethod(s_instance, "onFrameAvailable",
            Qt::QueuedConnection,
            Q_ARG(int, playerId));
    }
}

} // extern "C"
#endif

ExoPlayerBridge* ExoPlayerBridge::instance()
{
    if (!s_instance) {
        s_instance = new ExoPlayerBridge();
    }
    return s_instance;
}

ExoPlayerBridge::ExoPlayerBridge(QObject* parent)
    : QObject(parent)
{
#ifdef Q_OS_ANDROID
    // Initialize player manager
    m_playerManager = getPlayerManager();
    qDebug() << "[ExoPlayerBridge] Initialized";
#else
    qWarning() << "[ExoPlayerBridge] Only available on Android";
#endif
}

#ifdef Q_OS_ANDROID
QJniObject ExoPlayerBridge::getPlayerManager()
{
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticObjectMethod(
        "com/streamchat/app/StreamPlayerManager",
        "getInstance",
        "(Landroid/content/Context;)Lcom/streamchat/app/StreamPlayerManager;",
        context.object());
}
#endif

int ExoPlayerBridge::createPlayer()
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        m_playerManager = getPlayerManager();
    }

    jint playerId = m_playerManager.callMethod<jint>("createPlayer");
    qDebug() << "[ExoPlayerBridge] Created player" << playerId;
    return playerId;
#else
    return -1;
#endif
}

void ExoPlayerBridge::destroyPlayer(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("destroyPlayer", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::play(int playerId, const QString& url, const QString& title)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        qWarning() << "[ExoPlayerBridge] Player manager not valid";
        return;
    }

    qDebug() << "[ExoPlayerBridge] Playing" << url << "on player" << playerId;

    QJniObject jUrl = QJniObject::fromString(url);
    QJniObject jTitle = QJniObject::fromString(title.isEmpty() ? "Stream" : title);

    m_playerManager.callMethod<void>(
        "play",
        "(ILjava/lang/String;Ljava/lang/String;)V",
        playerId,
        jUrl.object<jstring>(),
        jTitle.object<jstring>());
#else
    Q_UNUSED(playerId)
    Q_UNUSED(url)
    Q_UNUSED(title)
#endif
}

void ExoPlayerBridge::pause(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("pause", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::resume(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("resume", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::stop(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("stop", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::setVolume(int playerId, float volume)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("setVolume", "(IF)V", playerId, volume);
    }
#else
    Q_UNUSED(playerId)
    Q_UNUSED(volume)
#endif
}

bool ExoPlayerBridge::enterPiP(int playerId)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        return false;
    }

    // Get current activity
    QJniObject activity = QNativeInterface::QAndroidApplication::context();

    return m_playerManager.callMethod<jboolean>(
        "enterPiP",
        "(Landroid/app/Activity;I)Z",
        activity.object(),
        playerId);
#else
    Q_UNUSED(playerId)
    return false;
#endif
}

void ExoPlayerBridge::createEmbeddedView(int playerId, int x, int y, int width, int height)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        return;
    }

    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    m_playerManager.callMethod<void>(
        "createEmbeddedView",
        "(Landroid/app/Activity;IIIII)V",
        activity.object(),
        playerId, x, y, width, height);
#else
    Q_UNUSED(playerId)
    Q_UNUSED(x)
    Q_UNUSED(y)
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
}

void ExoPlayerBridge::updateEmbeddedView(int playerId, int x, int y, int width, int height)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("updateEmbeddedView", "(IIIII)V",
            playerId, x, y, width, height);
    }
#else
    Q_UNUSED(playerId)
    Q_UNUSED(x)
    Q_UNUSED(y)
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
}

void ExoPlayerBridge::removeEmbeddedView(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("removeEmbeddedView", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

bool ExoPlayerBridge::hasOverlayPermission() const
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        return m_playerManager.callMethod<jboolean>("hasOverlayPermission");
    }
    return false;
#else
    return false;
#endif
}

void ExoPlayerBridge::requestOverlayPermission()
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        QJniObject activity = QNativeInterface::QAndroidApplication::context();
        m_playerManager.callMethod<void>(
            "requestOverlayPermission",
            "(Landroid/app/Activity;)V",
            activity.object());
    }
#endif
}

bool ExoPlayerBridge::createFloatingWindow(int playerId, int width, int height)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        return false;
    }

    return m_playerManager.callMethod<jboolean>(
        "createFloatingWindow",
        "(III)Z",
        playerId, width, height);
#else
    Q_UNUSED(playerId)
    Q_UNUSED(width)
    Q_UNUSED(height)
    return false;
#endif
}

void ExoPlayerBridge::removeFloatingWindow(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("removeFloatingWindow", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::moveFloatingWindow(int playerId, int x, int y)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("moveFloatingWindow", "(III)V", playerId, x, y);
    }
#else
    Q_UNUSED(playerId)
    Q_UNUSED(x)
    Q_UNUSED(y)
#endif
}

void ExoPlayerBridge::resizeFloatingWindow(int playerId, int width, int height)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("resizeFloatingWindow", "(III)V", playerId, width, height);
    }
#else
    Q_UNUSED(playerId)
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
}

void ExoPlayerBridge::startBackgroundAudio(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("startBackgroundAudio", "(I)V", playerId);
    }
#else
    Q_UNUSED(playerId)
#endif
}

void ExoPlayerBridge::stopBackgroundAudio()
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("stopBackgroundAudio");
    }
#endif
}

void ExoPlayerBridge::onStateChanged(int playerId, int state)
{
    qDebug() << "[ExoPlayerBridge] Player" << playerId << "state changed to" << state;
    emit playerStateChanged(playerId, state);
}

void ExoPlayerBridge::onError(int playerId, const QString& error)
{
    qWarning() << "[ExoPlayerBridge] Player" << playerId << "error:" << error;
    emit playerError(playerId, error);
}

void ExoPlayerBridge::onProgress(int playerId, qint64 position, qint64 duration)
{
    emit playerProgress(playerId, position, duration);
}

void ExoPlayerBridge::onFrameAvailable(int playerId)
{
    emit frameAvailable(playerId);
}

int ExoPlayerBridge::initTexture(int playerId)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        return -1;
    }

    jint textureId = m_playerManager.callMethod<jint>("initPlayerTexture", "(I)I", playerId);
    if (textureId > 0) {
        m_textureIds[playerId] = textureId;
        qDebug() << "[ExoPlayerBridge] Initialized texture" << textureId << "for player" << playerId;
    }
    return textureId;
#else
    Q_UNUSED(playerId)
    return -1;
#endif
}

void ExoPlayerBridge::initTextureExternal(int playerId, int textureId)
{
#ifdef Q_OS_ANDROID
    if (!m_playerManager.isValid()) {
        return;
    }

    m_playerManager.callMethod<void>("initPlayerTextureExternal", "(II)V", playerId, textureId);
    m_textureIds[playerId] = textureId;
    qDebug() << "[ExoPlayerBridge] Initialized external texture" << textureId << "for player" << playerId;
#else
    Q_UNUSED(playerId)
    Q_UNUSED(textureId)
#endif
}

void ExoPlayerBridge::updateTexture(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        m_playerManager.callMethod<void>("updatePlayerTexture", "(I)V", playerId);

        // Get updated transform matrix
        QJniObject matrixArray = m_playerManager.callObjectMethod(
            "getTextureTransformMatrix", "(I)[F", playerId);

        if (matrixArray.isValid()) {
            QJniEnvironment env;
            jfloatArray arr = matrixArray.object<jfloatArray>();
            if (arr) {
                jfloat* elements = env->GetFloatArrayElements(arr, nullptr);
                if (elements) {
                    // Android returns column-major 4x4 matrix
                    // Qt QMatrix4x4(float*) expects row-major, so we transpose
                    QMatrix4x4 matrix(
                        elements[0], elements[4], elements[8],  elements[12],
                        elements[1], elements[5], elements[9],  elements[13],
                        elements[2], elements[6], elements[10], elements[14],
                        elements[3], elements[7], elements[11], elements[15]
                    );
                    m_textureMatrices[playerId] = matrix;
                    env->ReleaseFloatArrayElements(arr, elements, JNI_ABORT);
                }
            }
        }
    }
#else
    Q_UNUSED(playerId)
#endif
}

int ExoPlayerBridge::getTextureId(int playerId)
{
#ifdef Q_OS_ANDROID
    return m_textureIds.value(playerId, 0);
#else
    Q_UNUSED(playerId)
    return 0;
#endif
}

QMatrix4x4 ExoPlayerBridge::getTextureMatrix(int playerId)
{
#ifdef Q_OS_ANDROID
    return m_textureMatrices.value(playerId, QMatrix4x4());
#else
    Q_UNUSED(playerId)
    return QMatrix4x4();
#endif
}

bool ExoPlayerBridge::isFrameAvailable(int playerId)
{
#ifdef Q_OS_ANDROID
    if (m_playerManager.isValid()) {
        return m_playerManager.callMethod<jboolean>("isFrameAvailable", "(I)Z", playerId);
    }
    return false;
#else
    Q_UNUSED(playerId)
    return false;
#endif
}

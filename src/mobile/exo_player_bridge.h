#pragma once

#include <QObject>
#include <QUrl>
#include <QHash>
#include <QMatrix4x4>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QJniEnvironment>
#endif

/**
 * C++ bridge to Android's ExoPlayer via JNI.
 * Provides HLS video playback, PiP mode, and floating windows.
 */
class ExoPlayerBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool overlayPermissionGranted READ hasOverlayPermission NOTIFY overlayPermissionChanged)

public:
    enum PlaybackState {
        StateIdle = 1,
        StateBuffering = 2,
        StateReady = 3,
        StateEnded = 4
    };
    Q_ENUM(PlaybackState)

    static ExoPlayerBridge* instance();

    // Player management
    Q_INVOKABLE int createPlayer();
    Q_INVOKABLE void destroyPlayer(int playerId);

    // Playback control
    Q_INVOKABLE void play(int playerId, const QString& url, const QString& title = QString());
    Q_INVOKABLE void pause(int playerId);
    Q_INVOKABLE void resume(int playerId);
    Q_INVOKABLE void stop(int playerId);
    Q_INVOKABLE void setVolume(int playerId, float volume);

    // PiP mode (native Android PiP - single window)
    Q_INVOKABLE bool enterPiP(int playerId);

    // Embedded view (renders inside app window, no permission needed)
    Q_INVOKABLE void createEmbeddedView(int playerId, int x, int y, int width, int height);
    Q_INVOKABLE void updateEmbeddedView(int playerId, int x, int y, int width, int height);
    Q_INVOKABLE void removeEmbeddedView(int playerId);

    // Floating overlay windows (multiple supported, needs permission)
    Q_INVOKABLE bool hasOverlayPermission() const;
    Q_INVOKABLE void requestOverlayPermission();
    Q_INVOKABLE bool createFloatingWindow(int playerId, int width = 0, int height = 0);
    Q_INVOKABLE void removeFloatingWindow(int playerId);
    Q_INVOKABLE void moveFloatingWindow(int playerId, int x, int y);
    Q_INVOKABLE void resizeFloatingWindow(int playerId, int width, int height);

    // Background audio
    Q_INVOKABLE void startBackgroundAudio(int playerId);
    Q_INVOKABLE void stopBackgroundAudio();

    // OpenGL texture rendering (for QML integration)
    Q_INVOKABLE int initTexture(int playerId);
    Q_INVOKABLE void initTextureExternal(int playerId, int textureId);  // Use texture created by Qt
    Q_INVOKABLE void updateTexture(int playerId);
    Q_INVOKABLE int getTextureId(int playerId);
    Q_INVOKABLE QMatrix4x4 getTextureMatrix(int playerId);
    Q_INVOKABLE bool isFrameAvailable(int playerId);

    // Called from Java via JNI - must be slots for QMetaObject::invokeMethod
public slots:
    void onStateChanged(int playerId, int state);
    void onError(int playerId, const QString& error);
    void onProgress(int playerId, qint64 position, qint64 duration);
    void onFrameAvailable(int playerId);

signals:
    void playerStateChanged(int playerId, int state);
    void playerError(int playerId, const QString& error);
    void playerProgress(int playerId, qint64 position, qint64 duration);
    void frameAvailable(int playerId);
    void overlayPermissionChanged();

private:
    explicit ExoPlayerBridge(QObject* parent = nullptr);

#ifdef Q_OS_ANDROID
    QJniObject getPlayerManager();
    QJniObject m_playerManager;
    QHash<int, int> m_textureIds;
    QHash<int, QMatrix4x4> m_textureMatrices;
#endif
};

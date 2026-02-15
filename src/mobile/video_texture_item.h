#ifndef VIDEO_TEXTURE_ITEM_H
#define VIDEO_TEXTURE_ITEM_H

#include <QQuickItem>
#include <QQmlEngine>
#include <QMatrix4x4>

// Forward declarations for scene graph types used internally
QT_BEGIN_NAMESPACE
class QSGNode;
QT_END_NAMESPACE

/**
 * QML item that renders video from ExoPlayer's SurfaceTexture using OpenGL ES.
 * Uses GL_TEXTURE_EXTERNAL_OES for zero-copy video rendering.
 */
class VideoTextureItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int playerId READ playerId WRITE setPlayerId NOTIFY playerIdChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit VideoTextureItem(QQuickItem* parent = nullptr);
    ~VideoTextureItem() override;

    int playerId() const { return m_playerId; }
    void setPlayerId(int id);

    bool hasFrame() const { return m_hasFrame; }

    Q_INVOKABLE void initTexture();

signals:
    void playerIdChanged();
    void hasFrameChanged();
    void frameAvailable();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private slots:
    void onFrameAvailable(int playerId);

private:
    int m_playerId = -1;
    int m_textureId = 0;
    bool m_hasFrame = false;
    bool m_textureInitialized = false;
    QMatrix4x4 m_transformMatrix;
};

#endif // VIDEO_TEXTURE_ITEM_H

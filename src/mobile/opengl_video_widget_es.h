#ifndef OPENGL_VIDEO_WIDGET_ES_H
#define OPENGL_VIDEO_WIDGET_ES_H

#include <QQuickItem>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QVideoSink>
#include <QVideoFrame>
#include <QMutex>
#include <atomic>

/**
 * OpenGL ES 3.0 video widget for QML on Android.
 * Renders YUV420P and NV12 video frames using GPU shaders.
 */
class OpenGLVideoWidgetES : public QQuickItem, protected QOpenGLFunctions {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVideoSink* videoSink READ videoSink CONSTANT)

public:
    explicit OpenGLVideoWidgetES(QQuickItem* parent = nullptr);
    ~OpenGLVideoWidgetES() override;

    QVideoSink* videoSink() { return m_videoSink; }

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private slots:
    void onVideoFrameChanged(const QVideoFrame& frame);
    void handleWindowChanged(QQuickWindow* window);

private:
    void initializeGL();
    void setupShaders();
    void cleanup();

    QVideoSink* m_videoSink;

    // OpenGL resources
    QOpenGLShaderProgram* m_yuv420pShader = nullptr;
    QOpenGLShaderProgram* m_nv12Shader = nullptr;

    GLuint m_textureY = 0;
    GLuint m_textureU = 0;
    GLuint m_textureV = 0;
    GLuint m_textureUV = 0;
    QSize m_textureSize;
    bool m_isNV12 = false;

    // Frame handling
    QVideoFrame m_pendingFrame;
    QMutex m_frameMutex;
    std::atomic<bool> m_hasNewFrame{false};

    bool m_initialized = false;
};

#endif // OPENGL_VIDEO_WIDGET_ES_H

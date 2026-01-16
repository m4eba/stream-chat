#ifndef OPENGL_VIDEO_WIDGET_H
#define OPENGL_VIDEO_WIDGET_H

#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QVideoSink>
#include <QVideoFrame>
#include <QMutex>
#include <atomic>

class OpenGLVideoWidget : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT

public:
    explicit OpenGLVideoWidget(QWidget* parent = nullptr);
    ~OpenGLVideoWidget() override;

    QVideoSink* videoSink() { return m_videoSink; }

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

private slots:
    void onVideoFrameChanged(const QVideoFrame& frame);

private:
    void setupShaders();

    QVideoSink* m_videoSink;

    // Shaders
    QOpenGLShaderProgram* m_yuv420pShader = nullptr;
    QOpenGLShaderProgram* m_nv12Shader = nullptr;

    // Textures for YUV planes
    GLuint m_textureY = 0;   // Y plane (both formats)
    GLuint m_textureU = 0;   // U plane (YUV420P only)
    GLuint m_textureV = 0;   // V plane (YUV420P only)
    GLuint m_textureUV = 0;  // UV interleaved plane (NV12 only)
    QSize m_textureSize;
    bool m_isNV12 = false;

    // Frame handling
    QVideoFrame m_pendingFrame;
    QMutex m_frameMutex;
    std::atomic<bool> m_hasNewFrame{false};

    // Vertex data for a quad
    GLuint m_vao = 0;
    GLuint m_vbo = 0;

    // Widget size for aspect ratio calculation
    int m_widgetWidth = 0;
    int m_widgetHeight = 0;
};

#endif // OPENGL_VIDEO_WIDGET_H

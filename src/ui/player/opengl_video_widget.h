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
    QOpenGLShaderProgram* m_yuvShader = nullptr;

    // Textures for YUV420P (3 planes: Y, U, V)
    GLuint m_textureY = 0;
    GLuint m_textureU = 0;
    GLuint m_textureV = 0;
    QSize m_textureSize;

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

#include "opengl_video_widget.h"
#include "core/logging.h"

static const char* vertexShaderSource = R"(
    #version 330 core
    layout(location = 0) in vec2 position;
    layout(location = 1) in vec2 texCoord;
    out vec2 TexCoord;
    void main() {
        gl_Position = vec4(position, 0.0, 1.0);
        TexCoord = texCoord;
    }
)";

// YUV420P to RGB shader (BT.601 color space)
static const char* yuv420pFragmentShader = R"(
    #version 330 core
    in vec2 TexCoord;
    out vec4 FragColor;
    uniform sampler2D texY;
    uniform sampler2D texU;
    uniform sampler2D texV;

    void main() {
        float y = texture(texY, TexCoord).r;
        float u = texture(texU, TexCoord).r - 0.5;
        float v = texture(texV, TexCoord).r - 0.5;

        // BT.601 conversion
        float r = y + 1.402 * v;
        float g = y - 0.344136 * u - 0.714136 * v;
        float b = y + 1.772 * u;

        FragColor = vec4(clamp(r, 0.0, 1.0), clamp(g, 0.0, 1.0), clamp(b, 0.0, 1.0), 1.0);
    }
)";

OpenGLVideoWidget::OpenGLVideoWidget(QWidget* parent)
    : QOpenGLWidget(parent)
    , m_videoSink(new QVideoSink(this))
{
    connect(m_videoSink, &QVideoSink::videoFrameChanged,
            this, &OpenGLVideoWidget::onVideoFrameChanged);

    setAutoFillBackground(false);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

OpenGLVideoWidget::~OpenGLVideoWidget()
{
    makeCurrent();
    if (m_textureY) glDeleteTextures(1, &m_textureY);
    if (m_textureU) glDeleteTextures(1, &m_textureU);
    if (m_textureV) glDeleteTextures(1, &m_textureV);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    delete m_yuvShader;
    doneCurrent();
}

void OpenGLVideoWidget::setupShaders()
{
    m_yuvShader = new QOpenGLShaderProgram(this);
    m_yuvShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource);
    m_yuvShader->addShaderFromSourceCode(QOpenGLShader::Fragment, yuv420pFragmentShader);
    if (!m_yuvShader->link()) {
        qWarning() << "[OpenGLVideo] Shader link error:" << m_yuvShader->log();
    }
}

void OpenGLVideoWidget::initializeGL()
{
    initializeOpenGLFunctions();

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    setupShaders();

    // Create VAO and VBO for fullscreen quad
    float vertices[] = {
        // Position    // TexCoord (flipped Y for OpenGL)
        -1.0f,  1.0f,  0.0f, 0.0f,
        -1.0f, -1.0f,  0.0f, 1.0f,
         1.0f, -1.0f,  1.0f, 1.0f,
        -1.0f,  1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 1.0f,
         1.0f,  1.0f,  1.0f, 0.0f,
    };

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    // Create textures for Y, U, V planes
    auto createTexture = [this](GLuint& tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    createTexture(m_textureY);
    createTexture(m_textureU);
    createTexture(m_textureV);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void OpenGLVideoWidget::resizeGL(int w, int h)
{
    m_widgetWidth = w;
    m_widgetHeight = h;
    glViewport(0, 0, w, h);
}

void OpenGLVideoWidget::paintGL()
{
    // Guard against invalid dimensions
    if (m_widgetWidth <= 0 || m_widgetHeight <= 0) {
        return;
    }

    // Clear entire widget with black first (for letterbox/pillarbox bars)
    glViewport(0, 0, m_widgetWidth, m_widgetHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    // Process pending frame
    if (m_hasNewFrame.exchange(false)) {
        QMutexLocker locker(&m_frameMutex);

        if (m_pendingFrame.isValid() && m_pendingFrame.map(QVideoFrame::ReadOnly)) {
            const int w = m_pendingFrame.width();
            const int h = m_pendingFrame.height();

            static bool logged = false;
            if (!logged) {
                qCDebug(lcPlayer) << "[OpenGLVideo] Frame:" << w << "x" << h
                         << "format:" << m_pendingFrame.pixelFormat()
                         << "planes:" << m_pendingFrame.planeCount();
                logged = true;
            }

            // YUV420P: Y at full res, U and V at half res
            const uchar* yData = m_pendingFrame.bits(0);
            const uchar* uData = m_pendingFrame.bits(1);
            const uchar* vData = m_pendingFrame.bits(2);

            int yStride = m_pendingFrame.bytesPerLine(0);
            int uStride = m_pendingFrame.bytesPerLine(1);
            int vStride = m_pendingFrame.bytesPerLine(2);

            int uvWidth = w / 2;
            int uvHeight = h / 2;

            // Upload Y plane
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m_textureY);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, yStride);
            if (m_textureSize != m_pendingFrame.size()) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, yData);
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, yData);
            }

            // Upload U plane
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, m_textureU);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, uStride);
            if (m_textureSize != m_pendingFrame.size()) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, uData);
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, uData);
            }

            // Upload V plane
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, m_textureV);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, vStride);
            if (m_textureSize != m_pendingFrame.size()) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, vData);
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, vData);
            }

            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            m_textureSize = m_pendingFrame.size();

            m_pendingFrame.unmap();
        }
    }

    if (m_textureSize.isEmpty() || !m_yuvShader) {
        return;
    }

    // Calculate viewport to maintain video aspect ratio (letterbox/pillarbox)
    float videoAspect = static_cast<float>(m_textureSize.width()) / m_textureSize.height();
    float widgetAspect = static_cast<float>(m_widgetWidth) / m_widgetHeight;

    int viewportX, viewportY, viewportW, viewportH;

    if (videoAspect > widgetAspect) {
        // Video is wider than widget - add black bars top/bottom (letterbox)
        viewportW = m_widgetWidth;
        viewportH = static_cast<int>(m_widgetWidth / videoAspect);
        viewportX = 0;
        viewportY = (m_widgetHeight - viewportH) / 2;
    } else {
        // Video is taller than widget - add black bars left/right (pillarbox)
        viewportH = m_widgetHeight;
        viewportW = static_cast<int>(m_widgetHeight * videoAspect);
        viewportX = (m_widgetWidth - viewportW) / 2;
        viewportY = 0;
    }

    glViewport(viewportX, viewportY, viewportW, viewportH);

    // Draw the quad with YUV textures
    m_yuvShader->bind();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_textureY);
    m_yuvShader->setUniformValue("texY", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_textureU);
    m_yuvShader->setUniformValue("texU", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_textureV);
    m_yuvShader->setUniformValue("texV", 2);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    m_yuvShader->release();
}

void OpenGLVideoWidget::onVideoFrameChanged(const QVideoFrame& frame)
{
    if (!frame.isValid()) {
        return;
    }

    {
        QMutexLocker locker(&m_frameMutex);
        m_pendingFrame = frame;
        m_hasNewFrame.store(true);
    }

    update();
}

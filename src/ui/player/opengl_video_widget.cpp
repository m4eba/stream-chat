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

// YUV420P to RGB shader (BT.601 color space) - 3 separate planes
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

// NV12 to RGB shader (BT.601 color space) - Y plane + interleaved UV plane
static const char* nv12FragmentShader = R"(
    #version 330 core
    in vec2 TexCoord;
    out vec4 FragColor;
    uniform sampler2D texY;
    uniform sampler2D texUV;

    void main() {
        float y = texture(texY, TexCoord).r;
        vec2 uv = texture(texUV, TexCoord).rg;
        float u = uv.r - 0.5;
        float v = uv.g - 0.5;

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
    if (m_textureUV) glDeleteTextures(1, &m_textureUV);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    delete m_yuv420pShader;
    delete m_nv12Shader;
    doneCurrent();
}

void OpenGLVideoWidget::setupShaders()
{
    // YUV420P shader (3 planes)
    m_yuv420pShader = new QOpenGLShaderProgram(this);
    m_yuv420pShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource);
    m_yuv420pShader->addShaderFromSourceCode(QOpenGLShader::Fragment, yuv420pFragmentShader);
    if (!m_yuv420pShader->link()) {
        qWarning() << "[OpenGLVideo] YUV420P shader link error:" << m_yuv420pShader->log();
    }

    // NV12 shader (2 planes)
    m_nv12Shader = new QOpenGLShaderProgram(this);
    m_nv12Shader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource);
    m_nv12Shader->addShaderFromSourceCode(QOpenGLShader::Fragment, nv12FragmentShader);
    if (!m_nv12Shader->link()) {
        qWarning() << "[OpenGLVideo] NV12 shader link error:" << m_nv12Shader->log();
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

    // Create textures for YUV planes
    auto createTexture = [this](GLuint& tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    createTexture(m_textureY);   // Y plane (both formats)
    createTexture(m_textureU);   // U plane (YUV420P)
    createTexture(m_textureV);   // V plane (YUV420P)
    createTexture(m_textureUV);  // UV interleaved (NV12)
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
            const int planeCount = m_pendingFrame.planeCount();

            static bool logged = false;
            if (!logged) {
                qCDebug(lcPlayer) << "[OpenGLVideo] Frame:" << w << "x" << h
                         << "format:" << m_pendingFrame.pixelFormat()
                         << "planes:" << planeCount;
                logged = true;
            }

            const uchar* yData = m_pendingFrame.bits(0);
            int yStride = m_pendingFrame.bytesPerLine(0);

            if (!yData || yStride <= 0) {
                qCWarning(lcPlayer) << "[OpenGLVideo] Invalid Y plane data";
                m_pendingFrame.unmap();
                return;
            }

            int uvWidth = w / 2;
            int uvHeight = h / 2;
            bool formatChanged = (m_textureSize != m_pendingFrame.size());

            // Upload Y plane (common to both formats)
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m_textureY);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, yStride);
            if (formatChanged) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, yData);
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, yData);
            }

            if (planeCount >= 3) {
                // YUV420P format (3 planes: Y, U, V)
                m_isNV12 = false;
                const uchar* uData = m_pendingFrame.bits(1);
                const uchar* vData = m_pendingFrame.bits(2);
                int uStride = m_pendingFrame.bytesPerLine(1);
                int vStride = m_pendingFrame.bytesPerLine(2);

                if (!uData || !vData || uStride <= 0 || vStride <= 0) {
                    qCWarning(lcPlayer) << "[OpenGLVideo] Invalid U/V plane data";
                    m_pendingFrame.unmap();
                    return;
                }

                // Upload U plane
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, m_textureU);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, uStride);
                if (formatChanged) {
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, uData);
                } else {
                    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, uData);
                }

                // Upload V plane
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, m_textureV);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, vStride);
                if (formatChanged) {
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, vData);
                } else {
                    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, vData);
                }
            } else if (planeCount == 2) {
                // NV12 format (2 planes: Y, UV interleaved)
                m_isNV12 = true;
                const uchar* uvData = m_pendingFrame.bits(1);
                int uvStride = m_pendingFrame.bytesPerLine(1);

                if (!uvData || uvStride <= 0) {
                    qCWarning(lcPlayer) << "[OpenGLVideo] Invalid UV plane data";
                    m_pendingFrame.unmap();
                    return;
                }

                // Upload UV interleaved plane (RG format for U and V)
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, m_textureUV);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, uvStride / 2);  // Stride is in bytes, but we're reading RG pairs
                if (formatChanged) {
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, uvWidth, uvHeight, 0, GL_RG, GL_UNSIGNED_BYTE, uvData);
                } else {
                    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RG, GL_UNSIGNED_BYTE, uvData);
                }
            } else {
                qCWarning(lcPlayer) << "[OpenGLVideo] Unsupported plane count:" << planeCount;
                m_pendingFrame.unmap();
                return;
            }

            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            m_textureSize = m_pendingFrame.size();

            m_pendingFrame.unmap();
        }
    }

    QOpenGLShaderProgram* shader = m_isNV12 ? m_nv12Shader : m_yuv420pShader;
    if (m_textureSize.isEmpty() || !shader) {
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

    // Draw the quad with appropriate shader
    shader->bind();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_textureY);
    shader->setUniformValue("texY", 0);

    if (m_isNV12) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textureUV);
        shader->setUniformValue("texUV", 1);
    } else {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textureU);
        shader->setUniformValue("texU", 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_textureV);
        shader->setUniformValue("texV", 2);
    }

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    shader->release();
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

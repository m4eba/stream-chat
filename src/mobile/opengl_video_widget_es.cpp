#include "opengl_video_widget_es.h"
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

// OpenGL ES 3.0 vertex shader
static const char* vertexShaderSourceES = R"(
    #version 300 es
    precision mediump float;
    in vec2 position;
    in vec2 texCoord;
    out vec2 TexCoord;
    void main() {
        gl_Position = vec4(position, 0.0, 1.0);
        TexCoord = texCoord;
    }
)";

// YUV420P to RGB shader (3 planes) - OpenGL ES 3.0
static const char* yuv420pFragmentShaderES = R"(
    #version 300 es
    precision mediump float;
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

// NV12 to RGB shader (2 planes) - OpenGL ES 3.0
static const char* nv12FragmentShaderES = R"(
    #version 300 es
    precision mediump float;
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

OpenGLVideoWidgetES::OpenGLVideoWidgetES(QQuickItem* parent)
    : QQuickItem(parent)
    , m_videoSink(new QVideoSink(this))
{
    setFlag(ItemHasContents, true);

    connect(m_videoSink, &QVideoSink::videoFrameChanged,
            this, &OpenGLVideoWidgetES::onVideoFrameChanged);
    connect(this, &QQuickItem::windowChanged,
            this, &OpenGLVideoWidgetES::handleWindowChanged);
}

OpenGLVideoWidgetES::~OpenGLVideoWidgetES()
{
    cleanup();
}

void OpenGLVideoWidgetES::handleWindowChanged(QQuickWindow* window)
{
    if (window) {
        connect(window, &QQuickWindow::beforeSynchronizing,
                this, &OpenGLVideoWidgetES::initializeGL, Qt::DirectConnection);
        connect(window, &QQuickWindow::sceneGraphInvalidated,
                this, &OpenGLVideoWidgetES::cleanup, Qt::DirectConnection);
        window->setColor(Qt::black);
    }
}

void OpenGLVideoWidgetES::initializeGL()
{
    if (m_initialized) return;

    initializeOpenGLFunctions();
    setupShaders();

    // Create textures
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
    createTexture(m_textureUV);

    m_initialized = true;
}

void OpenGLVideoWidgetES::setupShaders()
{
    // YUV420P shader
    m_yuv420pShader = new QOpenGLShaderProgram(this);
    m_yuv420pShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSourceES);
    m_yuv420pShader->addShaderFromSourceCode(QOpenGLShader::Fragment, yuv420pFragmentShaderES);
    if (!m_yuv420pShader->link()) {
        qWarning() << "[OpenGLVideoES] YUV420P shader link error:" << m_yuv420pShader->log();
    }

    // NV12 shader
    m_nv12Shader = new QOpenGLShaderProgram(this);
    m_nv12Shader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSourceES);
    m_nv12Shader->addShaderFromSourceCode(QOpenGLShader::Fragment, nv12FragmentShaderES);
    if (!m_nv12Shader->link()) {
        qWarning() << "[OpenGLVideoES] NV12 shader link error:" << m_nv12Shader->log();
    }
}

void OpenGLVideoWidgetES::cleanup()
{
    if (m_textureY) glDeleteTextures(1, &m_textureY);
    if (m_textureU) glDeleteTextures(1, &m_textureU);
    if (m_textureV) glDeleteTextures(1, &m_textureV);
    if (m_textureUV) glDeleteTextures(1, &m_textureUV);
    m_textureY = m_textureU = m_textureV = m_textureUV = 0;

    delete m_yuv420pShader;
    delete m_nv12Shader;
    m_yuv420pShader = nullptr;
    m_nv12Shader = nullptr;

    m_initialized = false;
}

void OpenGLVideoWidgetES::onVideoFrameChanged(const QVideoFrame& frame)
{
    if (!frame.isValid()) return;

    {
        QMutexLocker locker(&m_frameMutex);
        m_pendingFrame = frame;
        m_hasNewFrame.store(true);
    }

    update();
}

QSGNode* OpenGLVideoWidgetES::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*)
{
    // For QML integration, we would use QSGNode here
    // For now, this is a placeholder - actual rendering happens in paintGL equivalent

    if (!m_hasNewFrame.exchange(false)) {
        return oldNode;
    }

    QMutexLocker locker(&m_frameMutex);

    if (!m_pendingFrame.isValid() || !m_pendingFrame.map(QVideoFrame::ReadOnly)) {
        return oldNode;
    }

    const int w = m_pendingFrame.width();
    const int h = m_pendingFrame.height();
    const int planeCount = m_pendingFrame.planeCount();

    const uchar* yData = m_pendingFrame.bits(0);
    int yStride = m_pendingFrame.bytesPerLine(0);

    if (!yData || yStride <= 0) {
        m_pendingFrame.unmap();
        return oldNode;
    }

    int uvWidth = w / 2;
    int uvHeight = h / 2;
    bool formatChanged = (m_textureSize != m_pendingFrame.size());

    // Upload Y plane
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_textureY);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, yStride);
    if (formatChanged) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, yData);
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, yData);
    }

    if (planeCount >= 3) {
        // YUV420P
        m_isNV12 = false;
        const uchar* uData = m_pendingFrame.bits(1);
        const uchar* vData = m_pendingFrame.bits(2);
        int uStride = m_pendingFrame.bytesPerLine(1);
        int vStride = m_pendingFrame.bytesPerLine(2);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textureU);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, uStride);
        if (formatChanged) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, uData);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, uData);
        }

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_textureV);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, vStride);
        if (formatChanged) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, uvWidth, uvHeight, 0, GL_RED, GL_UNSIGNED_BYTE, vData);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RED, GL_UNSIGNED_BYTE, vData);
        }
    } else if (planeCount == 2) {
        // NV12
        m_isNV12 = true;
        const uchar* uvData = m_pendingFrame.bits(1);
        int uvStride = m_pendingFrame.bytesPerLine(1);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textureUV);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, uvStride / 2);
        if (formatChanged) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, uvWidth, uvHeight, 0, GL_RG, GL_UNSIGNED_BYTE, uvData);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvWidth, uvHeight, GL_RG, GL_UNSIGNED_BYTE, uvData);
        }
    }

    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    m_textureSize = m_pendingFrame.size();
    m_pendingFrame.unmap();

    return oldNode;
}

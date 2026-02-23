#include "video_texture_item.h"
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QSGNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGGeometryNode>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QDebug>

/**
 * Custom material for external OES texture (internal implementation)
 */
class VideoTextureMaterial : public QSGMaterial
{
public:
    VideoTextureMaterial();

    QSGMaterialType* type() const override;
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode renderMode) const override;
    int compare(const QSGMaterial* other) const override;

    void setTextureId(int id) { m_textureId = id; }
    int textureId() const { return m_textureId; }

    void setTransformMatrix(const QMatrix4x4& matrix) { m_transformMatrix = matrix; }
    const QMatrix4x4& transformMatrix() const { return m_transformMatrix; }

private:
    int m_textureId = 0;
    QMatrix4x4 m_transformMatrix;
};

/**
 * Custom shader for GL_TEXTURE_EXTERNAL_OES (internal implementation)
 */
class VideoTextureShader : public QSGMaterialShader
{
public:
    VideoTextureShader();

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override;
    void updateSampledImage(RenderState& state, int binding, QSGTexture** texture,
                           QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override;
};

#ifdef Q_OS_ANDROID
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include "exo_player_bridge.h"
#endif

// GL_TEXTURE_EXTERNAL_OES constant
#ifndef GL_TEXTURE_EXTERNAL_OES
#define GL_TEXTURE_EXTERNAL_OES 0x8D65
#endif

/**
 * Custom render node that uses direct OpenGL for external texture rendering
 */
class VideoTextureRenderNode : public QSGRenderNode
{
public:
    VideoTextureRenderNode(VideoTextureItem* item)
        : m_item(item)
    {
    }

    ~VideoTextureRenderNode() override
    {
        releaseResources();
    }

    void releaseResources() override
    {
        if (m_program) {
            delete m_program;
            m_program = nullptr;
        }
        if (m_vbo.isCreated()) {
            m_vbo.destroy();
        }
        if (m_textureId > 0) {
            QOpenGLFunctions* f = QOpenGLContext::currentContext()->functions();
            if (f) {
                f->glDeleteTextures(1, &m_textureId);
            }
            m_textureId = 0;
        }
        m_initialized = false;
    }

    StateFlags changedStates() const override
    {
        return BlendState | ScissorState | StencilState | DepthState;
    }

    RenderingFlags flags() const override
    {
        return BoundedRectRendering | DepthAwareRendering;
    }

    QRectF rect() const override
    {
        return QRectF(0, 0, m_item->width(), m_item->height());
    }

    void render(const RenderState* state) override
    {
#ifdef Q_OS_ANDROID
        if (!m_item || m_item->playerId() < 0) {
            return;
        }

        m_renderCount++;

        QOpenGLFunctions* f = QOpenGLContext::currentContext()->functions();

        // Initialize on first render
        if (!m_initialized) {
            initGL(f);
            m_initialized = true;
        }

        if (!m_program || !m_program->isLinked()) {
            return;
        }

        // Update VBO if size changed
        float currentW = m_item->width();
        float currentH = m_item->height();
        if (currentW != m_lastWidth || currentH != m_lastHeight) {
            updateVBO(currentW, currentH);
            m_lastWidth = currentW;
            m_lastHeight = currentH;
        }

        // Update texture from ExoPlayer
        ExoPlayerBridge::instance()->updateTexture(m_item->playerId());

        if (m_textureId <= 0) {
            return;
        }

        // Get transform matrix from ExoPlayer
        QMatrix4x4 texMatrix = ExoPlayerBridge::instance()->getTextureMatrix(m_item->playerId());

        if (m_renderCount % 60 == 0) {
            qDebug() << "[VideoTextureRenderNode] render #" << m_renderCount
                     << "size:" << currentW << "x" << currentH
                     << "texMatrix:" << texMatrix.row(0) << texMatrix.row(1);
        }

        // Save GL state
        f->glDisable(GL_DEPTH_TEST);
        f->glDisable(GL_STENCIL_TEST);
        f->glDisable(GL_SCISSOR_TEST);
        f->glEnable(GL_BLEND);
        f->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        m_program->bind();

        // Set uniforms
        QMatrix4x4 mvp = *state->projectionMatrix() * *matrix();
        m_program->setUniformValue(m_mvpLoc, mvp);
        m_program->setUniformValue(m_texMatrixLoc, texMatrix);
        m_program->setUniformValue(m_opacityLoc, float(inheritedOpacity()));

        // Bind external texture
        f->glActiveTexture(GL_TEXTURE0);
        f->glBindTexture(GL_TEXTURE_EXTERNAL_OES, m_textureId);
        m_program->setUniformValue(m_textureLoc, 0);

        // Draw quad
        m_vbo.bind();

        m_program->enableAttributeArray(m_posLoc);
        m_program->enableAttributeArray(m_texCoordLoc);
        m_program->setAttributeBuffer(m_posLoc, GL_FLOAT, 0, 2, 4 * sizeof(float));
        m_program->setAttributeBuffer(m_texCoordLoc, GL_FLOAT, 2 * sizeof(float), 2, 4 * sizeof(float));

        f->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        m_program->disableAttributeArray(m_posLoc);
        m_program->disableAttributeArray(m_texCoordLoc);

        m_vbo.release();
        m_program->release();

        f->glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0);
#else
        Q_UNUSED(state)
#endif
    }

private:
    void updateVBO(float w, float h)
    {
        if (!m_vbo.isCreated()) return;

        float vertices[] = {
            0, 0,   0, 1,  // bottom-left
            w, 0,   1, 1,  // bottom-right
            0, h,   0, 0,  // top-left
            w, h,   1, 0   // top-right
        };

        m_vbo.bind();
        m_vbo.write(0, vertices, sizeof(vertices));
        m_vbo.release();

        qDebug() << "[VideoTextureRenderNode] Updated VBO to size:" << w << "x" << h;
    }

    void initGL(QOpenGLFunctions* f)
    {
        // Create texture on the render thread (correct GL context)
        if (m_textureId <= 0) {
            GLuint texId;
            f->glGenTextures(1, &texId);
            m_textureId = texId;

            // Set up the external OES texture
            f->glBindTexture(GL_TEXTURE_EXTERNAL_OES, m_textureId);
            f->glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            f->glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            f->glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            f->glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            f->glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0);

            // Pass the texture to Java for SurfaceTexture attachment
            if (m_item && m_item->playerId() >= 0) {
                ExoPlayerBridge::instance()->initTextureExternal(m_item->playerId(), m_textureId);
                qDebug() << "[VideoTextureRenderNode] Created texture" << m_textureId
                         << "on render thread for player" << m_item->playerId();
            }
        }

        // Vertex shader
        const char* vertexShaderSource = R"(
            #version 100
            attribute highp vec2 position;
            attribute highp vec2 texCoord;
            varying highp vec2 vTexCoord;
            uniform highp mat4 mvp;
            uniform highp mat4 texMatrix;
            void main() {
                gl_Position = mvp * vec4(position, 0.0, 1.0);
                vTexCoord = (texMatrix * vec4(texCoord, 0.0, 1.0)).xy;
            }
        )";

        // Fragment shader with external OES texture
        const char* fragmentShaderSource = R"(
            #version 100
            #extension GL_OES_EGL_image_external : require
            precision mediump float;
            varying highp vec2 vTexCoord;
            uniform samplerExternalOES texture;
            uniform float opacity;
            void main() {
                vec4 color = texture2D(texture, vTexCoord);
                gl_FragColor = color * opacity;
            }
        )";

        m_program = new QOpenGLShaderProgram();
        if (!m_program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShaderSource)) {
            qWarning() << "Failed to compile vertex shader:" << m_program->log();
            return;
        }
        if (!m_program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentShaderSource)) {
            qWarning() << "Failed to compile fragment shader:" << m_program->log();
            return;
        }
        if (!m_program->link()) {
            qWarning() << "Failed to link shader program:" << m_program->log();
            return;
        }

        m_posLoc = m_program->attributeLocation("position");
        m_texCoordLoc = m_program->attributeLocation("texCoord");
        m_mvpLoc = m_program->uniformLocation("mvp");
        m_texMatrixLoc = m_program->uniformLocation("texMatrix");
        m_textureLoc = m_program->uniformLocation("texture");
        m_opacityLoc = m_program->uniformLocation("opacity");

        // Create VBO with quad vertices
        // Position (x, y) and texture coords (s, t)
        float w = m_item->width();
        float h = m_item->height();

        float vertices[] = {
            0, 0,   0, 1,  // bottom-left
            w, 0,   1, 1,  // bottom-right
            0, h,   0, 0,  // top-left
            w, h,   1, 0   // top-right
        };

        m_vbo.create();
        m_vbo.bind();
        m_vbo.allocate(vertices, sizeof(vertices));
        m_vbo.release();

        qDebug() << "[VideoTextureRenderNode] GL initialized, texture locations:"
                 << "pos=" << m_posLoc << "texCoord=" << m_texCoordLoc
                 << "mvp=" << m_mvpLoc << "texMatrix=" << m_texMatrixLoc;
    }

    VideoTextureItem* m_item = nullptr;
    QOpenGLShaderProgram* m_program = nullptr;
    QOpenGLBuffer m_vbo;
    bool m_initialized = false;
    GLuint m_textureId = 0;
    int m_renderCount = 0;
    float m_lastWidth = 0;
    float m_lastHeight = 0;

    int m_posLoc = -1;
    int m_texCoordLoc = -1;
    int m_mvpLoc = -1;
    int m_texMatrixLoc = -1;
    int m_textureLoc = -1;
    int m_opacityLoc = -1;
};

// VideoTextureItem implementation

VideoTextureItem::VideoTextureItem(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);

#ifdef Q_OS_ANDROID
    connect(ExoPlayerBridge::instance(), &ExoPlayerBridge::frameAvailable,
            this, &VideoTextureItem::onFrameAvailable);
#endif
}

VideoTextureItem::~VideoTextureItem()
{
}

void VideoTextureItem::setPlayerId(int id)
{
    qDebug() << "[VideoTextureItem] setPlayerId called:" << id << "(was:" << m_playerId << ")";
    if (m_playerId != id) {
        m_playerId = id;
        m_textureInitialized = false;

        // Reset hasFrame when player changes or stops
        if (id < 0 && m_hasFrame) {
            m_hasFrame = false;
            emit hasFrameChanged();
        }

        emit playerIdChanged();
        update();
    }
}

void VideoTextureItem::initTexture()
{
#ifdef Q_OS_ANDROID
    if (m_playerId >= 0 && !m_textureInitialized) {
        m_textureId = ExoPlayerBridge::instance()->initTexture(m_playerId);
        m_textureInitialized = (m_textureId > 0);
        qDebug() << "[VideoTextureItem] Initialized texture:" << m_textureId << "for player:" << m_playerId;
    }
#endif
}

void VideoTextureItem::onFrameAvailable(int playerId)
{
#ifdef Q_OS_ANDROID
    // Check if this frame is for our player
    if (playerId == m_playerId && m_playerId >= 0) {
        if (!m_hasFrame) {
            m_hasFrame = true;
            emit hasFrameChanged();
        }
        // Request repaint
        update();
    }
#else
    Q_UNUSED(playerId)
#endif
}

QSGNode* VideoTextureItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data)
{
    Q_UNUSED(data)

#ifdef Q_OS_ANDROID
    qDebug() << "[VideoTextureItem] updatePaintNode playerId:" << m_playerId
             << "size:" << width() << "x" << height() << "oldNode:" << oldNode;

    if (m_playerId < 0 || width() <= 0 || height() <= 0) {
        qDebug() << "[VideoTextureItem] Skipping - invalid state";
        delete oldNode;
        return nullptr;
    }

    // Texture initialization is handled by VideoTextureRenderNode::initGL()
    // on the render thread to ensure correct GL context

    VideoTextureRenderNode* node = static_cast<VideoTextureRenderNode*>(oldNode);
    if (!node) {
        node = new VideoTextureRenderNode(this);
    }

    // Mark dirty to ensure render is called
    node->markDirty(QSGNode::DirtyMaterial);

    return node;
#else
    Q_UNUSED(oldNode)
    return nullptr;
#endif
}

// Stub implementations for non-Android
VideoTextureMaterial::VideoTextureMaterial() {}
QSGMaterialType* VideoTextureMaterial::type() const { return nullptr; }
QSGMaterialShader* VideoTextureMaterial::createShader(QSGRendererInterface::RenderMode) const { return nullptr; }
int VideoTextureMaterial::compare(const QSGMaterial*) const { return 0; }

VideoTextureShader::VideoTextureShader() {}
bool VideoTextureShader::updateUniformData(RenderState&, QSGMaterial*, QSGMaterial*) { return false; }
void VideoTextureShader::updateSampledImage(RenderState&, int, QSGTexture**, QSGMaterial*, QSGMaterial*) {}

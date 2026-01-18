#include "emote_widget.h"
#include "services/image_cache.h"
#include <QBuffer>
#include <QTimer>

EmoteWidget::EmoteWidget(const Emote& emote, int height, QWidget* parent)
    : QLabel(parent)
    , m_emote(emote)
    , m_height(height)
    , m_animationTimer(new QTimer(this))
{
    setAlignment(Qt::AlignCenter);
    setToolTip(emote.code());
    setAttribute(Qt::WA_TranslucentBackground);

    // Set minimum height, width will be determined by aspect ratio
    setMinimumHeight(height);
    setMaximumHeight(height);

    connect(ImageCache::instance(), &ImageCache::imageLoaded,
            this, &EmoteWidget::onImageLoaded);
    connect(ImageCache::instance(), &ImageCache::animationLoaded,
            this, &EmoteWidget::onAnimationLoaded);

    // Timer for updating animated emotes (shared movies don't auto-update QLabel)
    connect(m_animationTimer, &QTimer::timeout, this, &EmoteWidget::updateAnimationFrame);

    loadEmote();
}

EmoteWidget::~EmoteWidget()
{
    // Movie is shared/owned by ImageCache, do NOT delete
}

void EmoteWidget::loadEmote()
{
    QUrl url = m_emote.bestUrl(m_height);

    if (m_emote.isAnimated()) {
        // Get shared animation from ImageCache (do NOT delete)
        QMovie* movie = ImageCache::instance()->getAnimation(url);
        if (movie && movie->isValid()) {
            m_movie = movie;
            // Use frameRect to get size for layout
            QRect frameRect = m_movie->frameRect();
            if (!frameRect.isEmpty()) {
                int scaledWidth = (frameRect.width() * m_height) / frameRect.height();
                setFixedWidth(scaledWidth);
            } else {
                setFixedWidth(m_height);
            }
            // Start timer to update frames (shared movie, can't use setMovie)
            m_animationTimer->start(33);  // ~30fps
            updateAnimationFrame();
        }
    } else {
        // Static image
        QPixmap pixmap = ImageCache::instance()->getImage(url);
        if (!pixmap.isNull()) {
            // Scale to height while preserving aspect ratio
            QPixmap scaled = pixmap.scaledToHeight(m_height, Qt::SmoothTransformation);
            setPixmap(scaled);
            setFixedWidth(scaled.width());
        }
    }
}

void EmoteWidget::onImageLoaded(const QUrl& url, const QPixmap& pixmap)
{
    QUrl emoteUrl = m_emote.bestUrl(m_height);
    if (url == emoteUrl && !m_movie) {
        // Scale to height while preserving aspect ratio
        QPixmap scaled = pixmap.scaledToHeight(m_height, Qt::SmoothTransformation);
        setPixmap(scaled);
        setFixedWidth(scaled.width());
    }
}

void EmoteWidget::onAnimationLoaded(const QUrl& url, QMovie* movie)
{
    Q_UNUSED(movie);
    QUrl emoteUrl = m_emote.bestUrl(m_height);
    if (url == emoteUrl) {
        // Skip if we already have a valid movie
        if (m_movie && m_movie->isValid()) {
            return;
        }

        // Get shared animation from ImageCache (do NOT delete)
        m_movie = ImageCache::instance()->getAnimation(url);
        if (m_movie && m_movie->isValid()) {
            // Use frameRect to get size for layout
            QRect frameRect = m_movie->frameRect();
            if (!frameRect.isEmpty()) {
                int scaledWidth = (frameRect.width() * m_height) / frameRect.height();
                setFixedWidth(scaledWidth);
            } else {
                setFixedWidth(m_height);
            }
            // Start timer to update frames (shared movie, can't use setMovie)
            if (!m_animationTimer->isActive()) {
                m_animationTimer->start(33);
            }
            updateAnimationFrame();
        }
    }
}

void EmoteWidget::updateAnimationFrame()
{
    // Re-fetch movie if it was evicted from cache
    if (!m_movie && m_emote.isAnimated()) {
        QUrl url = m_emote.bestUrl(m_height);
        m_movie = ImageCache::instance()->getAnimation(url);
    }

    if (m_movie && m_movie->state() == QMovie::Running) {
        QImage frame = m_movie->currentImage();
        if (!frame.isNull()) {
            QPixmap scaled = QPixmap::fromImage(frame).scaledToHeight(m_height, Qt::SmoothTransformation);
            setPixmap(scaled);
            if (scaled.width() != width()) {
                setFixedWidth(scaled.width());
            }
        }
    }
}

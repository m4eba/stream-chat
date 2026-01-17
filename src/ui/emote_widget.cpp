#include "emote_widget.h"
#include "services/image_cache.h"
#include <QBuffer>

EmoteWidget::EmoteWidget(const Emote& emote, int height, QWidget* parent)
    : QLabel(parent)
    , m_emote(emote)
    , m_height(height)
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

    loadEmote();
}

EmoteWidget::~EmoteWidget()
{
    if (m_movie) {
        m_movie->stop();
        delete m_movie;
    }
}

void EmoteWidget::loadEmote()
{
    QUrl url = m_emote.bestUrl(m_height);

    if (m_emote.isAnimated()) {
        // Try to get cached animation
        QMovie* movie = ImageCache::instance()->getAnimation(url, this);
        if (movie && movie->isValid()) {
            m_movie = movie;
            // Use frameRect to get size without decoding (safer)
            QRect frameRect = m_movie->frameRect();
            if (!frameRect.isEmpty()) {
                int scaledWidth = (frameRect.width() * m_height) / frameRect.height();
                m_movie->setScaledSize(QSize(scaledWidth, m_height));
                setFixedWidth(scaledWidth);
            } else {
                // Fallback: assume square emote
                setFixedWidth(m_height);
            }
            setMovie(m_movie);
            m_movie->start();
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
        // Skip if we already have a valid running movie
        if (m_movie && m_movie->isValid() && m_movie->state() == QMovie::Running) {
            return;
        }

        // Get our own copy of the animation from cache
        if (m_movie) {
            m_movie->stop();
            delete m_movie;
            m_movie = nullptr;
        }

        m_movie = ImageCache::instance()->getAnimation(url, this);
        if (m_movie && m_movie->isValid()) {
            // Use frameRect to get size without decoding (safer)
            QRect frameRect = m_movie->frameRect();
            if (!frameRect.isEmpty()) {
                int scaledWidth = (frameRect.width() * m_height) / frameRect.height();
                m_movie->setScaledSize(QSize(scaledWidth, m_height));
                setFixedWidth(scaledWidth);
            } else {
                // Fallback: assume square emote
                setFixedWidth(m_height);
            }
            setMovie(m_movie);
            m_movie->start();
        }
    }
}

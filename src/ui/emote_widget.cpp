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
        if (movie) {
            m_movie = movie;
            // Scale to height while preserving aspect ratio
            m_movie->setScaledSize(QSize());  // Reset first
            if (m_movie->isValid()) {
                QSize originalSize = m_movie->currentImage().size();
                if (!originalSize.isEmpty()) {
                    int scaledWidth = (originalSize.width() * m_height) / originalSize.height();
                    m_movie->setScaledSize(QSize(scaledWidth, m_height));
                    setFixedWidth(scaledWidth);
                }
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
    if (url == emoteUrl && !m_emote.isAnimated()) {
        // Scale to height while preserving aspect ratio
        QPixmap scaled = pixmap.scaledToHeight(m_height, Qt::SmoothTransformation);
        setPixmap(scaled);
        setFixedWidth(scaled.width());
    }
}

void EmoteWidget::onAnimationLoaded(const QUrl& url, QMovie* movie)
{
    QUrl emoteUrl = m_emote.bestUrl(m_height);
    if (url == emoteUrl && m_emote.isAnimated()) {
        // Get our own copy of the animation from cache
        if (m_movie) {
            m_movie->stop();
            delete m_movie;
        }

        m_movie = ImageCache::instance()->getAnimation(url, this);
        if (m_movie) {
            // Need to start movie first to get frame size
            m_movie->start();
            QSize originalSize = m_movie->currentImage().size();
            if (!originalSize.isEmpty()) {
                int scaledWidth = (originalSize.width() * m_height) / originalSize.height();
                m_movie->setScaledSize(QSize(scaledWidth, m_height));
                setFixedWidth(scaledWidth);
            }
            setMovie(m_movie);
        }
    }
}

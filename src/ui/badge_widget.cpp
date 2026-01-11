#include "badge_widget.h"
#include "services/image_cache.h"

BadgeWidget::BadgeWidget(const UserBadge& badge, int size, QWidget* parent)
    : QLabel(parent)
    , m_badge(badge)
    , m_size(size)
{
    setFixedSize(size, size);
    setAlignment(Qt::AlignCenter);
    setToolTip(badge.name.isEmpty() ? badge.id : badge.name);

    connect(ImageCache::instance(), &ImageCache::imageLoaded,
            this, &BadgeWidget::onImageLoaded);

    loadBadge();
}

void BadgeWidget::loadBadge()
{
    if (!m_badge.imageUrl.isValid()) {
        return;
    }

    QPixmap pixmap = ImageCache::instance()->getImage(m_badge.imageUrl, QSize(m_size, m_size));

    if (!pixmap.isNull()) {
        setPixmap(pixmap.scaled(m_size, m_size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void BadgeWidget::onImageLoaded(const QUrl& url, const QPixmap& pixmap)
{
    if (url == m_badge.imageUrl) {
        setPixmap(pixmap.scaled(m_size, m_size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

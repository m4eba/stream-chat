#include "vod_thumbnail.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include "core/vod_text.h"
#include "services/image_cache.h"
#include "vod/storyboards.h"

namespace {

// Fills the target, and cuts off what doesn't fit
QRectF coveringPart(const QSizeF& picture, const QSizeF& target)
{
    const QSizeF part = target.scaled(picture, Qt::KeepAspectRatio);
    return {QPointF((picture.width() - part.width()) / 2, (picture.height() - part.height()) / 2), part};
}

void drawBadge(QPainter& painter, const QString& text, const QPoint& corner, Qt::Alignment side, const QColor& color)
{
    QFont font = painter.font();
    font.setPixelSize(11);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    QRect badge(0, 0, painter.fontMetrics().horizontalAdvance(text) + 10, 17);
    badge.moveTopLeft(side & Qt::AlignRight ? corner - QPoint(badge.width(), 0) : corner);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(badge, 3, 3);
    painter.setPen(Qt::white);
    painter.drawText(badge, Qt::AlignCenter, text);
}

}  // namespace

VodThumbnail::VodThumbnail(const Vod& vod, const QSize& size, QWidget* parent)
    : QWidget(parent)
    , m_vod(vod)
{
    setObjectName("vodThumbnail");
    setFixedSize(size);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);

    if (vod.thumbnail.isValid()) {
        m_picture = ImageCache::instance()->getImage(vod.thumbnail);
        connect(ImageCache::instance(), &ImageCache::imageLoaded, this, [this](const QUrl& url, const QPixmap& picture) {
            if (url != m_vod.thumbnail) return;
            m_picture = picture;
            update();
        });
    }
    m_scrubDelay.setSingleShot(true);
    m_scrubDelay.setInterval(SCRUB_DELAY);
    connect(&m_scrubDelay, &QTimer::timeout, this, [this] {
        m_isScrubbing = true;
        update();
    });
    connect(Storyboards::instance(), &Storyboards::loaded, this, [this](PlatformType platform, const QString& id) {
        if (m_isScrubbing && platform == m_vod.platform && id == m_vod.id) update();
    });
}

double VodThumbnail::hoveredTime() const
{
    return m_vod.duration * qBound(0.0, double(m_mouseX) / qMax(1, width() - 1), 1.0);
}

void VodThumbnail::mouseMoveEvent(QMouseEvent* event)
{
    m_mouseX = event->pos().x();
    if (m_isScrubbing) update();
    else if (!m_scrubDelay.isActive() && m_vod.duration > 0) m_scrubDelay.start();
}

void VodThumbnail::mousePressEvent(QMouseEvent* event)
{
    m_mouseX = event->pos().x();
    m_isPressed = event->button() == Qt::LeftButton;
}

void VodThumbnail::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !std::exchange(m_isPressed, false) || !rect().contains(event->pos())) return;
    emit clicked(m_isScrubbing && !Storyboards::instance()->isMissing(m_vod) ? hoveredTime() : 0);
}

void VodThumbnail::leaveEvent(QEvent*)
{
    m_scrubDelay.stop();
    m_isScrubbing = false;
    m_isPressed = false;
    update();
}

void VodThumbnail::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath shape;
    shape.addRoundedRect(rect(), 6, 6);
    painter.setClipPath(shape);
    painter.fillRect(rect(), QColor("#26262c"));
    if (!m_picture.isNull()) painter.drawPixmap(QRectF(rect()), m_picture, coveringPart(m_picture.size(), size()));

    const bool canScrub = m_isScrubbing && !Storyboards::instance()->isMissing(m_vod);
    if (canScrub) {
        const double time = hoveredTime();
        const QImage picture = Storyboards::instance()->picture(m_vod, time);
        if (!picture.isNull()) painter.drawImage(QRectF(rect()), picture, coveringPart(picture.size(), size()));
        painter.fillRect(0, height() - 4, width(), 4, QColor(255, 255, 255, 70));
        painter.fillRect(0, height() - 4, m_mouseX, 4, QColor("#9147ff"));
        drawBadge(painter, durationText(time), {6, height() - 27}, Qt::AlignLeft, QColor("#9147ff"));
    }
    drawBadge(painter, durationText(m_vod.duration), {width() - 6, height() - 27}, Qt::AlignRight, QColor(0, 0, 0, 190));
    if (m_vod.isRunning) drawBadge(painter, "STILL LIVE", {6, 6}, Qt::AlignLeft, QColor("#eb0400"));
}

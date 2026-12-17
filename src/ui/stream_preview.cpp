#include "stream_preview.h"
#include "core/viewer_count.h"
#include "services/channel_store.h"
#include <QGuiApplication>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QVBoxLayout>

namespace {
constexpr QSize THUMBNAIL_SIZE(320, 180);
constexpr int THUMBNAIL_MAX_AGE_SECONDS = 60;
}

StreamPreview::StreamPreview(QWidget* parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    , m_network(new QNetworkAccessManager(this))
{
    setObjectName("streamPreview");
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 10);
    layout->setSpacing(6);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    m_image = new QLabel(this);
    m_image->setObjectName("previewThumbnail");
    m_image->setFixedSize(THUMBNAIL_SIZE);
    m_image->setStyleSheet("background: transparent;");
    layout->addWidget(m_image);

    // Titles come from streamers, so never interpret them as rich text
    m_title = new QLabel(this);
    m_title->setObjectName("previewTitle");
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);
    m_title->setFixedWidth(THUMBNAIL_SIZE.width());
    m_title->setStyleSheet("color: #efeff1; font-size: 13px; font-weight: 600; background: transparent;");
    layout->addWidget(m_title);

    m_details = new QLabel(this);
    m_details->setObjectName("previewDetails");
    m_details->setTextFormat(Qt::PlainText);
    m_details->setStyleSheet("color: #adadb8; font-size: 12px; background: transparent;");
    layout->addWidget(m_details);

    m_delay.setSingleShot(true);
    m_delay.setInterval(SHOW_DELAY_MS);
    connect(&m_delay, &QTimer::timeout, this, &StreamPreview::showCard);
}

void StreamPreview::scheduleFor(QWidget* anchor, const ChannelKey& key)
{
    cancel();
    m_anchor = anchor;
    m_key = key;
    m_delay.start();
}

void StreamPreview::cancel()
{
    m_delay.stop();
    hide();
}

void StreamPreview::showCard()
{
    const auto* channel = ChannelStore::instance()->channel(m_key);
    if (!channel || !channel->isLive || !m_anchor || !m_anchor->isVisible()) return;

    m_title->setText(channel->streamTitle.isEmpty() ? channel->displayName : channel->streamTitle);
    QStringList details;
    if (!channel->streamTitle.isEmpty()) details << channel->displayName;
    if (!channel->gameName.isEmpty()) details << channel->gameName;
    details << formatViewerCount(channel->viewerCount) + " viewers";
    m_details->setText(details.join(QString::fromUtf8("  ·  ")));

    const auto cached = m_thumbnails.value(m_key);
    setThumbnail(cached.pixmap);
    if (cached.pixmap.isNull()
        || cached.loadedAt.secsTo(QDateTime::currentDateTimeUtc()) >= THUMBNAIL_MAX_AGE_SECONDS)
        loadThumbnail(m_key, channel->thumbnailUrl);

    place();
    show();
}

void StreamPreview::loadThumbnail(const ChannelKey& key, const QString& url)
{
    if (url.isEmpty()) return;
    QString sized = url;
    sized.replace("{width}", QString::number(THUMBNAIL_SIZE.width()));
    sized.replace("{height}", QString::number(THUMBNAIL_SIZE.height()));

    QNetworkRequest request{QUrl(sized)};
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setTransferTimeout(10000);
    auto* reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
        reply->deleteLater();
        QPixmap image;
        if (reply->error() != QNetworkReply::NoError || !image.loadFromData(reply->readAll())) return;

        const qreal ratio = devicePixelRatioF();
        const QSize size = THUMBNAIL_SIZE * ratio;
        const QPixmap scaled = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        QPixmap rounded(size);
        rounded.fill(Qt::transparent);
        QPainter painter(&rounded);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(rounded.rect()), 4 * ratio, 4 * ratio);
        painter.setClipPath(path);
        painter.drawPixmap((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
        painter.end();
        rounded.setDevicePixelRatio(ratio);

        m_thumbnails[key] = {rounded, QDateTime::currentDateTimeUtc()};
        if (isVisible() && key == m_key) {
            setThumbnail(rounded);
            place();
        }
    });
}

void StreamPreview::setThumbnail(const QPixmap& pixmap)
{
    m_image->setPixmap(pixmap);
    m_image->setVisible(!pixmap.isNull());
}

void StreamPreview::place()
{
    if (!m_anchor) return;
    layout()->activate();
    const QSize size = sizeHint();
    const QPoint right = m_anchor->mapToGlobal(QPoint(m_anchor->width() + 8, 0));
    const auto* screen = m_anchor->screen();
    const QRect area = screen->availableGeometry();

    int x = right.x();
    if (x + size.width() > area.right()) x = m_anchor->mapToGlobal(QPoint(0, 0)).x() - size.width() - 8;
    const int y = qMax(area.top(), qMin(right.y(), area.bottom() - size.height()));
    move(qMax(area.left(), x), y);
}

void StreamPreview::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor("#3f3f46"));
    painter.setBrush(QColor("#1f1f23"));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

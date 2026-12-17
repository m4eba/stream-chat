#include "account_icon.h"
#include "services/account_manager.h"
#include "services/image_cache.h"
#include <QPainter>
#include <QPainterPath>

void paintAccountIcon(QPainter& painter, const QRectF& rect, const QPixmap& picture, const QString& name)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    QPainterPath circle;
    circle.addEllipse(rect);
    if (!picture.isNull()) {
        painter.setClipPath(circle);
        painter.drawPixmap(rect, picture, picture.rect());
    } else {
        painter.fillPath(circle, QColor(63, 63, 70));
        if (name.isEmpty()) {
            painter.setPen(QPen(QColor(161, 161, 170), rect.width() * 0.09));
            painter.setClipPath(circle);
            const qreal unit = rect.width() / 16;
            painter.drawEllipse(QRectF(rect.x() + 5 * unit, rect.y() + 2.5 * unit, 6 * unit, 6 * unit));
            painter.drawArc(QRectF(rect.x() + 3 * unit, rect.y() + 10 * unit, 10 * unit, 8 * unit), 0, 180 * 16);
        } else {
            QFont font = painter.font();
            font.setPixelSize(qRound(rect.height() * 0.625));
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(QColor(239, 239, 241));
            painter.drawText(rect, Qt::AlignCenter, name.left(1).toUpper());
        }
    }
    painter.restore();
}

AccountIcon::AccountIcon(int accountId, QWidget* parent)
    : QWidget(parent)
    , m_accountId(accountId)
{
    setFixedSize(16, 16);
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, &AccountIcon::loadAccount);
    connect(ImageCache::instance(), &ImageCache::imageLoaded, this, [this](const QUrl& url, const QPixmap& picture) {
        if (url != m_pictureUrl) return;
        m_picture = picture;
        update();
    });
    loadAccount();
}

void AccountIcon::loadAccount()
{
    m_name.clear();
    m_pictureUrl.clear();
    for (const auto& account : AccountManager::instance()->getAllAccounts()) {
        if (account.id != m_accountId) continue;
        m_name = account.displayName.isEmpty() ? account.username : account.displayName;
        m_pictureUrl = account.profileImageUrl;
    }
    m_picture = m_pictureUrl.isEmpty() ? QPixmap() : ImageCache::instance()->getImage(m_pictureUrl);
    setToolTip(m_name.isEmpty() ? "Anonymous (read-only)" : "Chatting as " + m_name);
    update();
}

void AccountIcon::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    paintAccountIcon(painter, rect(), m_picture, m_name);
}

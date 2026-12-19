#include "play_button.h"
#include <QApplication>
#include <QCursor>
#include <QDataStream>
#include <QDrag>
#include <QFontMetrics>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>

PlayButton::PlayButton(const ConnectionKey& key, const QString& channelName, QWidget* parent)
    : QPushButton(parent)
    , m_key(key)
    , m_channelName(channelName)
{
    setIcon(QIcon(":/icons/play.svg"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip("Open in video player\nDrag onto a chat or player to place it there");
}

void PlayButton::setChannel(const ConnectionKey& key, const QString& channelName)
{
    m_key = key;
    m_channelName = channelName;
}

void PlayButton::mousePressEvent(QMouseEvent* event)
{
    m_dragStartPos = event->pos();
    QPushButton::mousePressEvent(event);
}

void PlayButton::mouseMoveEvent(QMouseEvent* event)
{
    // isDown() alone isn't enough: it turns false as soon as the pointer leaves the button
    if (!(event->buttons() & Qt::LeftButton)
        || (event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QPushButton::mouseMoveEvent(event);
        return;
    }
    setDown(false);

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << static_cast<int>(m_key.platform) << m_key.channelId << m_key.accountId << m_channelName
           << m_key.view;
    auto* mimeData = new QMimeData;
    mimeData->setData("application/x-streamchat-video", data);

    const QString label = QString::fromUtf8("▶  ") + m_channelName;
    QPixmap pixmap(fontMetrics().horizontalAdvance(label) + 24, 28);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#9147ff"));
    painter.drawRoundedRect(pixmap.rect(), 6, 6);
    painter.setFont(font());
    painter.setPen(Qt::white);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, label);
    painter.end();

    auto* drag = new QDrag(this);
    drag->setMimeData(mimeData);
    drag->setPixmap(pixmap);
    drag->setHotSpot({12, 14});

    QPointer<PlayButton> guard(this);
    const auto result = drag->exec(Qt::CopyAction);
    if (guard && result == Qt::IgnoreAction && !QApplication::topLevelAt(QCursor::pos())) emit clicked();
}

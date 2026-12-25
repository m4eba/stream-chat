#ifndef STATE_ICON_H
#define STATE_ICON_H

#include <QIcon>
#include <QPainter>

// One of the app's icons for a button. Qt shows white ones the same when the button is disabled; this one is faint
inline QIcon stateIcon(const QString& name, int size)
{
    const QPixmap picture = QIcon(":/icons/" + name + ".svg").pixmap(size, size);
    QPixmap faded(picture.size());
    faded.setDevicePixelRatio(picture.devicePixelRatio());
    faded.fill(Qt::transparent);
    QPainter painter(&faded);
    painter.setOpacity(0.3);
    painter.drawPixmap(0, 0, picture);
    painter.end();
    QIcon icon(picture);
    icon.addPixmap(faded, QIcon::Disabled);
    return icon;
}

#endif // STATE_ICON_H

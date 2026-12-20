#ifndef VOD_TEXT_H
#define VOD_TEXT_H

#include <QLocale>
#include <QStringList>
#include "core/models/vod.h"
#include "core/viewer_count.h"

// 4:05 or 1:04:05
inline QString durationText(double seconds)
{
    const int total = qMax(0, int(seconds));
    const QString rest = QString("%1:%2").arg(total / 60 % 60, total >= 3600 ? 2 : 1, 10, QChar('0'))
                             .arg(total % 60, 2, 10, QChar('0'));
    return total >= 3600 ? QString::number(total / 3600) + ':' + rest : rest;
}

inline QString vodDateText(const Vod& vod)
{
    return QLocale(QLocale::English).toString(vod.start.toLocalTime(), "ddd, d MMM yyyy, hh:mm");
}

inline QString vodDetailsText(const Vod& vod)
{
    QStringList details{vodDateText(vod)};
    if (!vod.category.isEmpty()) details << vod.category;
    if (vod.views >= 0) details << formatViewerCount(vod.views) + " views";
    return details.join(QString::fromUtf8(" · "));
}

#endif // VOD_TEXT_H

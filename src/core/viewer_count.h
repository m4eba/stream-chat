#ifndef VIEWER_COUNT_H
#define VIEWER_COUNT_H

#include <QString>

// 950 -> "950", 18400 -> "18.4K", 1200000 -> "1.2M"
inline QString formatViewerCount(int count)
{
    if (count >= 1000000) return QString("%1M").arg(count / 1000000.0, 0, 'f', 1);
    if (count >= 1000) return QString("%1K").arg(count / 1000.0, 0, 'f', 1);
    return QString::number(count);
}

#endif // VIEWER_COUNT_H

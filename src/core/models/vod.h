#ifndef VOD_H
#define VOD_H

#include <QDateTime>
#include <QList>
#include <QRect>
#include <QString>
#include <QUrl>
#include "platform_type.h"

/**
 * A recorded stream.
 */
struct Vod {
    PlatformType platform = PlatformType::Twitch;
    QString id;
    QString channelId;
    QString channelName;  // Login
    QString displayName;
    QString title;
    QString category;
    QDateTime start;
    double duration = 0;  // Seconds. Still grows while isRunning
    int views = -1;       // -1: unknown
    bool isRunning = false;
    QUrl thumbnail;
    QUrl storyboard;  // Twitch: its description. Kick: set with playlist
    QUrl playlist;    // Only Kick, and not in lists

    bool isValid() const { return !id.isEmpty(); }
};

/**
 * Small pictures of a VOD at regular times, many on one sheet.
 */
struct Storyboard {
    QSize tile;
    int columns = 1;
    int rows = 1;
    int count = 0;
    double interval = 0;  // Seconds between two pictures
    QList<QUrl> sheets;

    bool isValid() const { return count > 0 && interval > 0 && !tile.isEmpty() && !sheets.isEmpty(); }
    bool hasSinglePictures() const { return columns * rows == 1; }
    int indexAt(double seconds) const { return qBound(0, int(seconds / interval), count - 1); }
    int sheetOf(int index) const { return index / (columns * rows); }
    QRect tileRect(int index) const
    {
        const int place = index % (columns * rows);
        return {QPoint(place % columns * tile.width(), place / columns * tile.height()), tile};
    }
};

#endif // VOD_H

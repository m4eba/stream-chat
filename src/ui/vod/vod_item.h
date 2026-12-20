#ifndef VOD_ITEM_H
#define VOD_ITEM_H

#include <QFrame>
#include "core/models/vod.h"

/**
 * One VOD in the browser, as a tile or as a row with more details.
 */
class VodItem : public QFrame {
    Q_OBJECT

public:
    VodItem(const Vod& vod, bool isTile, QWidget* parent = nullptr);

signals:
    void playRequested(const Vod& vod, double seconds);
};

#endif // VOD_ITEM_H

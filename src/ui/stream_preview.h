#ifndef STREAM_PREVIEW_H
#define STREAM_PREVIEW_H

#include <QDateTime>
#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include "core/models/channel_key.h"

class QLabel;
class QNetworkAccessManager;

// Card with thumbnail, title, category and viewers, shown next to a live channel on hover
class StreamPreview : public QWidget {
    Q_OBJECT

public:
    explicit StreamPreview(QWidget* parent);

    // Shows the card next to `anchor` after a short delay. Offline channels get no card.
    void scheduleFor(QWidget* anchor, const ChannelKey& key);
    void cancel();

    static constexpr int SHOW_DELAY_MS = 350;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Thumbnail {
        QPixmap pixmap;
        QDateTime loadedAt;
    };

    void showCard();
    void loadThumbnail(const ChannelKey& key, const QString& url);
    void setThumbnail(const QPixmap& pixmap);
    void place();

    QPointer<QWidget> m_anchor;
    ChannelKey m_key;
    QTimer m_delay;
    QNetworkAccessManager* m_network;
    QHash<ChannelKey, Thumbnail> m_thumbnails;
    QLabel* m_image;
    QLabel* m_title;
    QLabel* m_details;
};

#endif // STREAM_PREVIEW_H

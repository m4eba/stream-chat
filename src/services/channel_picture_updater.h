#ifndef CHANNEL_PICTURE_UPDATER_H
#define CHANNEL_PICTURE_UPDATER_H

#include <QObject>
#include <QTimer>
#include <QUrl>
#include "core/models/channel_key.h"

/**
 * Keeps the channel pictures in ChannelStore up to date. The address of a picture
 * changes with every new upload, and Kick stops serving the old one.
 */
class ChannelPictureUpdater : public QObject {
    Q_OBJECT

public:
    explicit ChannelPictureUpdater(QObject* parent = nullptr,
                                   const QString& kickApiUrl = QStringLiteral("https://kick.com/api/v2/channels/"));

    void refresh();

signals:
    // Also when the address is the same as before
    void pictureFound(const ChannelKey& key, const QUrl& url);

private:
    void fetchTwitch(const ChannelKey& key, const QString& login);
    void fetchKick(const ChannelKey& key, const QString& slug);
    void setPicture(const ChannelKey& key, const QString& url);

    QString m_kickApiUrl;
    QTimer m_timer;
};

#endif // CHANNEL_PICTURE_UPDATER_H

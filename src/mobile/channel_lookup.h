#ifndef CHANNEL_LOOKUP_H
#define CHANNEL_LOOKUP_H

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include "core/models/platform_type.h"

class QNetworkReply;

/**
 * Finds the id of a channel the user typed in. Chats, emotes and badges are
 * loaded by id, so a channel can't be joined with its name alone.
 */
class ChannelLookup : public QObject {
    Q_OBJECT

public:
    struct Channel {
        PlatformType platform = PlatformType::Twitch;
        QString id;
        QString name;  // As used in the channel's address
        QString displayName;
        QUrl profileImageUrl;
    };

    explicit ChannelLookup(QUrl kickApi = QUrl("https://kick.com/api/v2/channels/"), QObject* parent = nullptr);

    // Reads a name, "@name" or channel address. An address also sets the
    // platform. The name is empty if the input can't be a channel.
    static Channel parse(const QString& input, PlatformType platform);

    void find(const QString& input, PlatformType platform);
    void cancel();

signals:
    void found(const ChannelLookup::Channel& channel);
    void failed(const QString& error);

private:
    void onReply(QNetworkReply* reply, Channel channel);

    QUrl m_kickApi;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
};

#endif // CHANNEL_LOOKUP_H

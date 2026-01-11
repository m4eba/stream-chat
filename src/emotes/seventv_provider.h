#ifndef SEVENTV_PROVIDER_H
#define SEVENTV_PROVIDER_H

#include "emote_provider.h"
#include <QWebSocket>

class SevenTVProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit SevenTVProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::SevenTV; }
    QString providerName() const override { return "7TV"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

    // Subscribe to real-time emote updates
    void subscribeToChannel(const QString& channelId);
    void unsubscribeFromChannel(const QString& channelId);

signals:
    void emoteAdded(const QString& channelId, const Emote& emote);
    void emoteRemoved(const QString& channelId, const QString& emoteId);
    void emoteUpdated(const QString& channelId, const Emote& emote);

private slots:
    void onWebSocketConnected();
    void onWebSocketDisconnected();
    void onWebSocketMessage(const QString& message);

private:
    Emote parseEmote(const QJsonObject& obj);
    void connectWebSocket();

    QWebSocket* m_webSocket;
    QStringList m_subscriptions;
    bool m_wsConnected = false;

    static const QString API_BASE_URL;
    static const QString CDN_BASE_URL;
    static const QString EVENTS_URL;
};

#endif // SEVENTV_PROVIDER_H

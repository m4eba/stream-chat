#ifndef TWITCH_EMOTE_PROVIDER_H
#define TWITCH_EMOTE_PROVIDER_H

#include "emote_provider.h"

class QNetworkAccessManager;

class TwitchEmoteProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit TwitchEmoteProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::Twitch; }
    QString providerName() const override { return "Twitch"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

    // Every emote the owner of the token may use, grouped by channel
    void fetchUserEmotes(const QString& userId, const QString& accessToken);

signals:
    void userEmotesLoaded(const QString& accessToken, const QList<EmoteSection>& sections);
    void userEmotesFailed(const QString& accessToken, bool needsSignIn);

private:
    QList<Emote> parseEmotes(const QJsonArray& data);

    QNetworkAccessManager* m_network;
};

#endif // TWITCH_EMOTE_PROVIDER_H

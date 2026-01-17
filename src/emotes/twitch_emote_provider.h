#ifndef TWITCH_EMOTE_PROVIDER_H
#define TWITCH_EMOTE_PROVIDER_H

#include "emote_provider.h"

class TwitchEmoteProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit TwitchEmoteProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::Twitch; }
    QString providerName() const override { return "Twitch"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

private:
    QList<Emote> parseEmotes(const QJsonArray& data);

    static const QString PROXY_URL;
};

#endif // TWITCH_EMOTE_PROVIDER_H

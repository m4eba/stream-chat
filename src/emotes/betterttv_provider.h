#ifndef BETTERTTV_PROVIDER_H
#define BETTERTTV_PROVIDER_H

#include "emote_provider.h"

class BetterTTVProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit BetterTTVProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::BetterTTV; }
    QString providerName() const override { return "BetterTTV"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

private:
    Emote parseEmote(const QJsonObject& obj, bool isShared = false);

    static const QString API_BASE_URL;
    static const QString CDN_BASE_URL;
};

#endif // BETTERTTV_PROVIDER_H

#ifndef FFZ_PROVIDER_H
#define FFZ_PROVIDER_H

#include "emote_provider.h"

class FFZProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit FFZProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::FrankerFaceZ; }
    QString providerName() const override { return "FrankerFaceZ"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

private:
    Emote parseEmote(const QJsonObject& obj);

    static const QString API_BASE_URL;
};

#endif // FFZ_PROVIDER_H

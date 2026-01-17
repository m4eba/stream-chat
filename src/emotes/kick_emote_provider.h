#ifndef KICK_EMOTE_PROVIDER_H
#define KICK_EMOTE_PROVIDER_H

#include "emote_provider.h"
#include <QJsonDocument>

class KickEmoteProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit KickEmoteProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::Kick; }
    QString providerName() const override { return "Kick"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

private:
    QList<Emote> parseEmotes(const QJsonDocument& doc);
};

#endif // KICK_EMOTE_PROVIDER_H

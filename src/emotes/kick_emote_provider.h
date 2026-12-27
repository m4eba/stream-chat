#ifndef KICK_EMOTE_PROVIDER_H
#define KICK_EMOTE_PROVIDER_H

#include "emote_provider.h"
#include <QJsonDocument>
#include <QSet>

class KickEmoteProvider : public EmoteProviderInterface {
    Q_OBJECT

public:
    explicit KickEmoteProvider(QObject* parent = nullptr);

    EmoteProvider providerType() const override { return EmoteProvider::Kick; }
    QString providerName() const override { return "Kick"; }

    void fetchGlobalEmotes() override;
    void fetchChannelEmotes(const QString& channelId) override;

    // Emotes from channels the user is subscribed to and others only they have, grouped by channel.
    // Takes a login of kick.com; its public API offers no such list
    void fetchUserEmotes(const QString& sessionToken);

    // Kick lists the emotes everybody has with those of each channel
    bool isGlobal(const Emote& emote) const { return m_globalIds.contains(emote.id()); }
    // Can be used in any channel, but only by subscribers of the one it is from
    bool isSubscriberOnly(const Emote& emote) const { return m_subscriberOnlyIds.contains(emote.id()); }

    QList<EmoteSection> parseSections(const QJsonDocument& doc);

signals:
    void userEmotesLoaded(const QString& sessionToken, const QList<EmoteSection>& sections);
    void userEmotesFailed(const QString& sessionToken, bool needsSignIn);

private:
    void checkSession(const QString& sessionToken);

    QSet<QString> m_globalIds;
    QSet<QString> m_subscriberOnlyIds;
};

#endif // KICK_EMOTE_PROVIDER_H

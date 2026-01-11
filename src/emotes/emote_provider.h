#ifndef EMOTE_PROVIDER_H
#define EMOTE_PROVIDER_H

#include <QObject>
#include <QList>
#include "core/models/emote.h"

class EmoteProviderInterface : public QObject {
    Q_OBJECT

public:
    explicit EmoteProviderInterface(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~EmoteProviderInterface() = default;

    virtual EmoteProvider providerType() const = 0;
    virtual QString providerName() const = 0;

    virtual void fetchGlobalEmotes() = 0;
    virtual void fetchChannelEmotes(const QString& channelId) = 0;

signals:
    void globalEmotesLoaded(const QList<Emote>& emotes);
    void channelEmotesLoaded(const QString& channelId, const QList<Emote>& emotes);
    void errorOccurred(const QString& error);
};

#endif // EMOTE_PROVIDER_H

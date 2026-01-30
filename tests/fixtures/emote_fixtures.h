#ifndef EMOTE_FIXTURES_H
#define EMOTE_FIXTURES_H

#include "core/models/emote.h"
#include <QList>
#include <QString>

/**
 * Fixture factory for creating test emotes and emote sets
 */
namespace Fixtures {

// Individual emote creation
Emote twitchEmote(const QString& code = "Kappa", const QString& id = "25");
Emote bttvEmote(const QString& code = "catJAM", const QString& id = "60cdc7e12b192e0014cbf29b");
Emote seventvEmote(const QString& code = "peepoHappy", const QString& id = "6047b5b1bb1d82100b68de11");
Emote ffzEmote(const QString& code = "Pog", const QString& id = "1234567");
Emote animatedEmote(const QString& code = "PogU", bool animated = true);
Emote kickEmote(const QString& code = "Pog", const QString& id = "1");

// Collection of emotes
QList<Emote> globalEmotes();
QList<Emote> channelEmotes(const QString& channelName = "testchannel");
QList<Emote> mixedEmotes();
QList<Emote> emotesForProvider(const QString& provider);
QList<Emote> animatedEmotes();

}

#endif // EMOTE_FIXTURES_H

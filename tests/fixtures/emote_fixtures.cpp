#include "emote_fixtures.h"
#include <QUrl>

namespace Fixtures {

// Individual emote creation
Emote twitchEmote(const QString& code, const QString& id) {
    return Emote(id, code, EmoteProvider::Twitch, QUrl("https://example.com/" + id + ".png"));
}

Emote bttvEmote(const QString& code, const QString& id) {
    return Emote(id, code, EmoteProvider::BetterTTV, QUrl("https://example.com/" + id + ".png"));
}

Emote seventvEmote(const QString& code, const QString& id) {
    return Emote(id, code, EmoteProvider::SevenTV, QUrl("https://example.com/" + id + ".png"));
}

Emote ffzEmote(const QString& code, const QString& id) {
    return Emote(id, code, EmoteProvider::FrankerFaceZ, QUrl("https://example.com/" + id + ".png"));
}

Emote animatedEmote(const QString& code, bool animated) {
    return Emote("animated-" + code, code, EmoteProvider::BetterTTV,
                 QUrl("https://example.com/" + code + ".gif"), QUrl(), QUrl(), true);
}

Emote kickEmote(const QString& code, const QString& id) {
    return Emote(id, code, EmoteProvider::Kick, QUrl("https://example.com/" + id + ".png"));
}

// Collections of emotes
QList<Emote> globalEmotes() {
    QList<Emote> emotes;

    emotes.append(twitchEmote("Kappa", "25"));
    emotes.append(twitchEmote("PogU", "305954156"));
    emotes.append(twitchEmote("monkas", "490377833"));
    emotes.append(twitchEmote("pepeG", "531835158"));

    return emotes;
}

QList<Emote> channelEmotes(const QString& channelName) {
    QList<Emote> emotes;

    emotes.append(bttvEmote("catJAM", "60cdc7e12b192e0014cbf29b"));
    emotes.append(bttvEmote("pepeD", "5c4f5e6d3e8c6c7a1b2c3d4e"));
    emotes.append(seventvEmote("peepoHappy", "6047b5b1bb1d82100b68de11"));
    emotes.append(ffzEmote("Pog", "1234567"));

    return emotes;
}

QList<Emote> mixedEmotes() {
    QList<Emote> emotes = globalEmotes();
    QList<Emote> channelEmotesList = channelEmotes();
    emotes.append(channelEmotesList);
    return emotes;
}

QList<Emote> emotesForProvider(const QString& provider) {
    QList<Emote> emotes;

    if (provider == "Twitch") {
        emotes.append(twitchEmote("Kappa", "25"));
        emotes.append(twitchEmote("PogU", "305954156"));
    } else if (provider == "BTTV") {
        emotes.append(bttvEmote("catJAM", "60cdc7e12b192e0014cbf29b"));
        emotes.append(bttvEmote("pepeD", "5c4f5e6d3e8c6c7a1b2c3d4e"));
    } else if (provider == "7TV") {
        emotes.append(seventvEmote("peepoHappy", "6047b5b1bb1d82100b68de11"));
        emotes.append(seventvEmote("Clueless", "614c7a6c5c2d3a1b5f4e9c7d"));
    } else if (provider == "FFZ") {
        emotes.append(ffzEmote("Pog", "1234567"));
        emotes.append(ffzEmote("PogChamp", "1234568"));
    } else if (provider == "Kick") {
        emotes.append(kickEmote("Pog", "1"));
        emotes.append(kickEmote("Kappa", "2"));
    }

    return emotes;
}

QList<Emote> animatedEmotes() {
    QList<Emote> emotes;

    emotes.append(animatedEmote("PogU", true));
    emotes.append(animatedEmote("catJAM", true));
    emotes.append(animatedEmote("pepeD", true));

    return emotes;
}

}

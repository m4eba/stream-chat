#ifndef EMOTE_H
#define EMOTE_H

#include <QString>
#include <QUrl>
#include <QSharedPointer>

enum class EmoteProvider {
    Twitch,
    BetterTTV,
    SevenTV,
    FrankerFaceZ,
    Kick,
    YouTube,
    Emoji
};

inline QString emoteProviderToString(EmoteProvider provider) {
    switch (provider) {
        case EmoteProvider::Twitch: return "twitch";
        case EmoteProvider::BetterTTV: return "betterttv";
        case EmoteProvider::SevenTV: return "7tv";
        case EmoteProvider::FrankerFaceZ: return "ffz";
        case EmoteProvider::Kick: return "kick";
        case EmoteProvider::YouTube: return "youtube";
        case EmoteProvider::Emoji: return "emoji";
    }
    return "unknown";
}

inline EmoteProvider emoteProviderFromString(const QString& str) {
    QString lower = str.toLower();
    if (lower == "twitch") return EmoteProvider::Twitch;
    if (lower == "betterttv" || lower == "bttv") return EmoteProvider::BetterTTV;
    if (lower == "7tv" || lower == "seventv") return EmoteProvider::SevenTV;
    if (lower == "ffz" || lower == "frankerfacez") return EmoteProvider::FrankerFaceZ;
    if (lower == "kick") return EmoteProvider::Kick;
    if (lower == "youtube") return EmoteProvider::YouTube;
    if (lower == "emoji") return EmoteProvider::Emoji;
    return EmoteProvider::Twitch;
}

class Emote {
public:
    Emote() = default;
    Emote(const QString& id,
          const QString& code,
          EmoteProvider provider,
          const QUrl& url1x,
          const QUrl& url2x = QUrl(),
          const QUrl& url4x = QUrl(),
          bool isAnimated = false,
          bool isZeroWidth = false);

    QString id() const { return m_id; }
    QString code() const { return m_code; }
    EmoteProvider provider() const { return m_provider; }
    QUrl url1x() const { return m_url1x; }
    QUrl url2x() const { return m_url2x.isEmpty() ? m_url1x : m_url2x; }
    QUrl url4x() const { return m_url4x.isEmpty() ? url2x() : m_url4x; }
    bool isAnimated() const { return m_isAnimated; }
    bool isZeroWidth() const { return m_isZeroWidth; }

    QUrl bestUrl(int size = 28) const;

    bool isValid() const { return !m_id.isEmpty() && !m_code.isEmpty(); }

    bool operator==(const Emote& other) const {
        return m_id == other.m_id && m_provider == other.m_provider;
    }

private:
    QString m_id;
    QString m_code;
    EmoteProvider m_provider = EmoteProvider::Twitch;
    QUrl m_url1x;
    QUrl m_url2x;
    QUrl m_url4x;
    bool m_isAnimated = false;
    bool m_isZeroWidth = false;
};

using EmotePtr = QSharedPointer<Emote>;

#endif // EMOTE_H

#ifndef EMOTE_H
#define EMOTE_H

#include <QString>
#include <QUrl>
#include <QSharedPointer>
#include <QJsonObject>
#include <QList>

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
          bool isZeroWidth = false,
          int width = 0,
          int height = 0);

    QString id() const { return m_id; }
    QString code() const { return m_code; }
    EmoteProvider provider() const { return m_provider; }
    QUrl url1x() const { return m_url1x; }
    QUrl url2x() const { return m_url2x.isEmpty() ? m_url1x : m_url2x; }
    QUrl url4x() const { return m_url4x.isEmpty() ? url2x() : m_url4x; }
    bool isAnimated() const { return m_isAnimated; }
    bool isZeroWidth() const { return m_isZeroWidth; }

    // Base dimensions (typically 1x size)
    int baseWidth() const { return m_width; }
    int baseHeight() const { return m_height; }
    bool hasDimensions() const { return m_width > 0 && m_height > 0; }

    // Get scaled width for a target height
    int widthForHeight(int targetHeight) const {
        if (!hasDimensions()) return targetHeight; // Assume square
        return (m_width * targetHeight) / m_height;
    }

    QUrl bestUrl(int size = 28) const;

    bool isValid() const { return !m_id.isEmpty() && !m_code.isEmpty(); }

    bool operator==(const Emote& other) const {
        return m_id == other.m_id && m_provider == other.m_provider;
    }

    // JSON serialization for disk caching
    QJsonObject toJson() const;
    static Emote fromJson(const QJsonObject& obj);

private:
    QString m_id;
    QString m_code;
    EmoteProvider m_provider = EmoteProvider::Twitch;
    QUrl m_url1x;
    QUrl m_url2x;
    QUrl m_url4x;
    bool m_isAnimated = false;
    bool m_isZeroWidth = false;
    int m_width = 0;   // Base width (1x size)
    int m_height = 0;  // Base height (1x size)
};

using EmotePtr = QSharedPointer<Emote>;

// Emotes shown together under one title, such as those of one channel
struct EmoteSection {
    QString title;
    QList<Emote> emotes;
};

#endif // EMOTE_H

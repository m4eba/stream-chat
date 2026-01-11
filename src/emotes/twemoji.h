#ifndef TWEMOJI_H
#define TWEMOJI_H

#include <QString>
#include <QUrl>
#include <QList>
#include <QPair>

struct EmojiMatch {
    int startPos;
    int length;
    QString codepoints;  // Hyphen-separated hex codepoints
    QUrl url;
};

class Twemoji {
public:
    // Find all emoji in text, returns list of matches with positions
    static QList<EmojiMatch> findEmoji(const QString& text);

    // Convert emoji codepoints to Twemoji CDN URL
    static QUrl getUrl(const QString& codepoints);

    // Check if a character is part of an emoji
    static bool isEmoji(uint codepoint);

private:
    static const QString CDN_BASE_URL;
};

#endif // TWEMOJI_H

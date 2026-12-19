#include "twemoji.h"

const QString Twemoji::CDN_BASE_URL = "https://cdn.jsdelivr.net/gh/twitter/twemoji@latest/assets/72x72";

bool Twemoji::isEmoji(uint cp) {
    // Common emoji ranges
    if (cp >= 0x1F600 && cp <= 0x1F64F) return true;  // Emoticons
    if (cp >= 0x1F300 && cp <= 0x1F5FF) return true;  // Misc Symbols and Pictographs
    if (cp >= 0x1F680 && cp <= 0x1F6FF) return true;  // Transport and Map
    if (cp >= 0x1F700 && cp <= 0x1F77F) return true;  // Alchemical Symbols
    if (cp >= 0x1F780 && cp <= 0x1F7FF) return true;  // Geometric Shapes Extended
    if (cp >= 0x1F800 && cp <= 0x1F8FF) return true;  // Supplemental Arrows-C
    if (cp >= 0x1F900 && cp <= 0x1F9FF) return true;  // Supplemental Symbols and Pictographs
    if (cp >= 0x1FA00 && cp <= 0x1FA6F) return true;  // Chess Symbols
    if (cp >= 0x1FA70 && cp <= 0x1FAFF) return true;  // Symbols and Pictographs Extended-A
    if (cp >= 0x2600 && cp <= 0x26FF) return true;    // Misc symbols
    if (cp >= 0x2700 && cp <= 0x27BF) return true;    // Dingbats
    if (cp >= 0x231A && cp <= 0x231B) return true;    // Watch, Hourglass
    if (cp >= 0x23E9 && cp <= 0x23F3) return true;    // Media control
    if (cp >= 0x23F8 && cp <= 0x23FA) return true;    // More media control
    if (cp >= 0x25AA && cp <= 0x25AB) return true;    // Squares
    if (cp >= 0x25B6 && cp <= 0x25C0) return true;    // Triangles
    if (cp >= 0x25FB && cp <= 0x25FE) return true;    // Squares
    if (cp >= 0x2614 && cp <= 0x2615) return true;    // Umbrella, Hot beverage
    if (cp >= 0x2648 && cp <= 0x2653) return true;    // Zodiac
    if (cp >= 0x267F && cp <= 0x267F) return true;    // Wheelchair
    if (cp >= 0x2693 && cp <= 0x2693) return true;    // Anchor
    if (cp >= 0x26A1 && cp <= 0x26A1) return true;    // High voltage
    if (cp >= 0x26AA && cp <= 0x26AB) return true;    // Circles
    if (cp >= 0x26BD && cp <= 0x26BE) return true;    // Soccer, Baseball
    if (cp >= 0x26C4 && cp <= 0x26C5) return true;    // Snowman, Sun
    if (cp >= 0x26CE && cp <= 0x26CE) return true;    // Ophiuchus
    if (cp >= 0x26D4 && cp <= 0x26D4) return true;    // No entry
    if (cp >= 0x26EA && cp <= 0x26EA) return true;    // Church
    if (cp >= 0x26F2 && cp <= 0x26F3) return true;    // Fountain, Golf
    if (cp >= 0x26F5 && cp <= 0x26F5) return true;    // Sailboat
    if (cp >= 0x26FA && cp <= 0x26FA) return true;    // Tent
    if (cp >= 0x26FD && cp <= 0x26FD) return true;    // Fuel pump
    if (cp >= 0x2702 && cp <= 0x2702) return true;    // Scissors
    if (cp >= 0x2705 && cp <= 0x2705) return true;    // Check mark
    if (cp >= 0x2708 && cp <= 0x270D) return true;    // Airplane to Writing hand
    if (cp >= 0x270F && cp <= 0x270F) return true;    // Pencil
    if (cp >= 0x2712 && cp <= 0x2712) return true;    // Black nib
    if (cp >= 0x2714 && cp <= 0x2714) return true;    // Check mark
    if (cp >= 0x2716 && cp <= 0x2716) return true;    // X mark
    if (cp >= 0x271D && cp <= 0x271D) return true;    // Latin cross
    if (cp >= 0x2721 && cp <= 0x2721) return true;    // Star of David
    if (cp >= 0x2728 && cp <= 0x2728) return true;    // Sparkles
    if (cp >= 0x2733 && cp <= 0x2734) return true;    // Eight spoked asterisk
    if (cp >= 0x2744 && cp <= 0x2744) return true;    // Snowflake
    if (cp >= 0x2747 && cp <= 0x2747) return true;    // Sparkle
    if (cp >= 0x274C && cp <= 0x274C) return true;    // Cross mark
    if (cp >= 0x274E && cp <= 0x274E) return true;    // Cross mark
    if (cp >= 0x2753 && cp <= 0x2755) return true;    // Question marks
    if (cp >= 0x2757 && cp <= 0x2757) return true;    // Exclamation mark
    if (cp >= 0x2763 && cp <= 0x2764) return true;    // Heart exclamation, Heart
    if (cp >= 0x2795 && cp <= 0x2797) return true;    // Plus, Minus, Division
    if (cp >= 0x27A1 && cp <= 0x27A1) return true;    // Right arrow
    if (cp >= 0x27B0 && cp <= 0x27B0) return true;    // Curly loop
    if (cp >= 0x27BF && cp <= 0x27BF) return true;    // Double curly loop
    if (cp >= 0x2934 && cp <= 0x2935) return true;    // Arrows
    if (cp >= 0x2B05 && cp <= 0x2B07) return true;    // Arrows
    if (cp >= 0x2B1B && cp <= 0x2B1C) return true;    // Squares
    if (cp >= 0x2B50 && cp <= 0x2B50) return true;    // Star
    if (cp >= 0x2B55 && cp <= 0x2B55) return true;    // Circle
    if (cp >= 0x3030 && cp <= 0x3030) return true;    // Wavy dash
    if (cp >= 0x303D && cp <= 0x303D) return true;    // Part alternation mark
    if (cp >= 0x3297 && cp <= 0x3297) return true;    // Circled Ideograph Congratulation
    if (cp >= 0x3299 && cp <= 0x3299) return true;    // Circled Ideograph Secret
    if (cp == 0x00A9 || cp == 0x00AE) return true;    // Copyright, Registered
    if (cp == 0x2122) return true;                     // Trademark

    // Regional indicator symbols (flags)
    if (cp >= 0x1F1E0 && cp <= 0x1F1FF) return true;

    // Keycap sequences base characters
    if (cp >= 0x0030 && cp <= 0x0039) return false;   // 0-9 (only emoji with keycap)
    if (cp == 0x0023 || cp == 0x002A) return false;   // # and * (only emoji with keycap)

    return false;
}

QUrl Twemoji::getUrl(const QString& codepoints) {
    return QUrl(CDN_BASE_URL + "/" + codepoints + ".png");
}

QList<EmojiMatch> Twemoji::findEmoji(const QString& text) {
    QList<EmojiMatch> matches;

    int i = 0;
    while (i < text.length()) {
        uint cp;
        int charLen;

        // Get codepoint (handle surrogate pairs)
        if (text[i].isHighSurrogate() && i + 1 < text.length() && text[i + 1].isLowSurrogate()) {
            cp = QChar::surrogateToUcs4(text[i], text[i + 1]);
            charLen = 2;
        } else {
            cp = text[i].unicode();
            charLen = 1;
        }

        if (isEmoji(cp)) {
            int startPos = i;
            QStringList codepoints;

            // Add first codepoint
            codepoints.append(QString::number(cp, 16));
            i += charLen;

            // Continue collecting modifiers, ZWJ sequences, variation selectors
            while (i < text.length()) {
                uint nextCp;
                int nextCharLen;

                if (text[i].isHighSurrogate() && i + 1 < text.length() && text[i + 1].isLowSurrogate()) {
                    nextCp = QChar::surrogateToUcs4(text[i], text[i + 1]);
                    nextCharLen = 2;
                } else {
                    nextCp = text[i].unicode();
                    nextCharLen = 1;
                }

                // Variation selector (FE0F = emoji style, FE0E = text style)
                if (nextCp == 0xFE0F) {
                    codepoints.append("fe0f");
                    i += nextCharLen;
                    continue;
                }
                if (nextCp == 0xFE0E) {
                    // Text style - skip it, don't render as emoji
                    i += nextCharLen;
                    continue;
                }

                // Zero-width joiner
                if (nextCp == 0x200D) {
                    codepoints.append("200d");
                    i += nextCharLen;
                    continue;
                }

                // Skin tone modifiers
                if (nextCp >= 0x1F3FB && nextCp <= 0x1F3FF) {
                    codepoints.append(QString::number(nextCp, 16));
                    i += nextCharLen;
                    continue;
                }

                // Keycap combining mark
                if (nextCp == 0x20E3) {
                    codepoints.append("20e3");
                    i += nextCharLen;
                    continue;
                }

                // Regional indicators (for flags - need pairs)
                if (nextCp >= 0x1F1E0 && nextCp <= 0x1F1FF) {
                    codepoints.append(QString::number(nextCp, 16));
                    i += nextCharLen;
                    continue;
                }

                // Another emoji after ZWJ
                if (codepoints.last() == "200d" && isEmoji(nextCp)) {
                    codepoints.append(QString::number(nextCp, 16));
                    i += nextCharLen;
                    continue;
                }

                // Not part of this emoji sequence
                break;
            }

            // Twemoji names files without fe0f, except for joined emoji
            if (!codepoints.contains("200d")) codepoints.removeAll("fe0f");
            QString codepointsStr = codepoints.join("-");

            EmojiMatch match;
            match.startPos = startPos;
            match.length = i - startPos;
            match.codepoints = codepointsStr;
            match.url = getUrl(codepointsStr);
            matches.append(match);
        } else {
            i += charLen;
        }
    }

    return matches;
}

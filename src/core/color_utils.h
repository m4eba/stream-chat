#ifndef COLOR_UTILS_H
#define COLOR_UTILS_H

#include <QColor>
#include <QList>
#include <QString>
#include <cmath>
#include <random>

namespace ColorUtils {

// Background of the chat message area
inline const QColor CHAT_BACKGROUND("#18181b");

// Translucent tints painted over the background of special messages
inline const QColor HIGHLIGHT_TINT(145, 71, 255, 20);
inline const QColor SUBSCRIPTION_TINT(145, 71, 255, 15);
inline const QColor RAID_TINT(255, 107, 107, 15);

// Lightest row a username can appear on: RAID_TINT over CHAT_BACKGROUND
inline const QColor LIGHTEST_ROW_BACKGROUND("#261d20");

// WCAG AA contrast ratio for normal-size text
constexpr double MIN_TEXT_CONTRAST = 4.5;

// WCAG relative luminance, 0 (black) to 1 (white)
inline double relativeLuminance(const QColor& color)
{
    auto linear = [](double channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
         + 0.0722 * linear(color.blueF());
}

// WCAG contrast ratio, 1 (identical) to 21 (black on white)
inline double contrastRatio(const QColor& a, const QColor& b)
{
    double la = relativeLuminance(a);
    double lb = relativeLuminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

// Lighten a color just enough to be readable on a dark background, keeping its hue.
// Colors that already have enough contrast are returned unchanged.
inline QColor ensureReadable(const QColor& color, const QColor& background,
                             double minRatio = MIN_TEXT_CONTRAST)
{
    if (contrastRatio(color, background) >= minRatio) {
        return color;
    }

    float hue, saturation, lightness;
    color.getHslF(&hue, &saturation, &lightness);

    // Luminance rises with HSL lightness, so bisect for the darkest readable one
    float low = lightness;
    float high = 1.0f;
    QColor result = Qt::white;
    for (int i = 0; i < 10; ++i) {
        float mid = (low + high) / 2;
        // Round to 8 bits per channel so the ratio holds for the painted color
        QColor candidate(QColor::fromHslF(hue, saturation, mid).rgb());
        if (contrastRatio(candidate, background) >= minRatio) {
            result = candidate;
            high = mid;
        } else {
            low = mid;
        }
    }
    return result;
}

// Color to paint a chat user's name with, given the color they chose (may be invalid).
// Uses the lightest row for every message so a name looks the same on all of them.
inline QColor usernameColor(const QColor& userColor)
{
    return ensureReadable(userColor.isValid() ? userColor : QColor("#9147ff"),
                          LIGHTEST_ROW_BACKGROUND);
}

// Stable color for a Twitch user who has not chosen one
inline QColor defaultTwitchColor(const QString& name)
{
    static const QList<QColor> defaultColors = {
        QColor("#FF0000"), QColor("#0000FF"), QColor("#008000"), QColor("#B22222"),
        QColor("#FF7F50"), QColor("#9ACD32"), QColor("#FF4500"), QColor("#2E8B57"),
        QColor("#DAA520"), QColor("#D2691E"), QColor("#5F9EA0"), QColor("#1E90FF"),
        QColor("#FF69B4"), QColor("#8A2BE2"), QColor("#00FF7F")
    };

    // FNV-1a: unlike qHash, its result is the same across Qt versions and platforms
    quint32 hash = 2166136261u;
    for (char byte : name.toLower().toUtf8()) {
        hash = (hash ^ static_cast<quint8>(byte)) * 16777619u;
    }
    return defaultColors[hash % defaultColors.size()];
}

// Generate a distinctive color that's different from existing colors
inline QColor generateDistinctiveColor(const QList<QColor>& existingColors)
{
    // Use HSV for better color distinction
    // These are pre-defined distinct hues (roughly 30 degrees apart on color wheel)
    static const std::vector<int> distinctHues = {
        0,    // Red
        30,   // Orange
        60,   // Yellow
        120,  // Green
        180,  // Cyan
        210,  // Sky blue
        240,  // Blue
        270,  // Purple
        300,  // Magenta
        330   // Pink
    };

    // Find which hues are already used
    std::vector<bool> hueUsed(distinctHues.size(), false);

    for (const QColor& color : existingColors) {
        if (!color.isValid()) continue;

        int h = color.hsvHue();
        // Find the closest distinct hue
        for (size_t i = 0; i < distinctHues.size(); ++i) {
            int diff = std::abs(h - distinctHues[i]);
            if (diff > 180) diff = 360 - diff;
            if (diff < 20) {
                hueUsed[i] = true;
                break;
            }
        }
    }

    // Find first unused hue
    int selectedHue = 0;
    for (size_t i = 0; i < distinctHues.size(); ++i) {
        if (!hueUsed[i]) {
            selectedHue = distinctHues[i];
            break;
        }
    }

    // If all hues are used, pick a random one with slight variation
    if (existingColors.size() >= static_cast<int>(distinctHues.size())) {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> hueDist(0, 359);
        std::uniform_int_distribution<> satDist(180, 255);
        std::uniform_int_distribution<> valDist(180, 255);

        selectedHue = hueDist(gen);
        return QColor::fromHsv(selectedHue, satDist(gen), valDist(gen));
    }

    // Return a bright, saturated color with the selected hue
    return QColor::fromHsv(selectedHue, 200, 220);
}

// List of predefined colors that work well on dark backgrounds
inline QList<QColor> presetColors()
{
    return {
        QColor("#FF6B6B"),  // Coral red
        QColor("#4ECDC4"),  // Teal
        QColor("#45B7D1"),  // Sky blue
        QColor("#96CEB4"),  // Sage green
        QColor("#FFEAA7"),  // Pale yellow
        QColor("#DDA0DD"),  // Plum
        QColor("#98D8C8"),  // Mint
        QColor("#F7DC6F"),  // Soft yellow
        QColor("#BB8FCE"),  // Light purple
        QColor("#85C1E9"),  // Light blue
        QColor("#F8B500"),  // Golden
        QColor("#58D68D"),  // Green
        QColor("#EC7063"),  // Light red
        QColor("#5DADE2"),  // Bright blue
        QColor("#AF7AC5"),  // Medium purple
        QColor("#48C9B0"),  // Turquoise
    };
}

} // namespace ColorUtils

#endif // COLOR_UTILS_H

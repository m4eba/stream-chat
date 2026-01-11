#ifndef COLOR_UTILS_H
#define COLOR_UTILS_H

#include <QColor>
#include <QList>
#include <random>

namespace ColorUtils {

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

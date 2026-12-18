#include "app_font.h"
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>

QFont appFont()
{
    QFont font = QGuiApplication::font();
    const QStringList installed = QFontDatabase::families();

    // An alias such as "Sans" has to be resolved first: fallback fonts are
    // ignored for characters like spaces and digits only behind a real family
    QString family = QFontInfo(font).family();
    for (const auto* preferred : {"Inter", "Segoe UI", "Roboto"}) {
        if (!installed.contains(QLatin1String(preferred))) continue;
        family = preferred;
        break;
    }

    QStringList families{family};
    const QString emoji = QStringLiteral("Noto Color Emoji");
    if (installed.contains(emoji)) families << emoji;
    font.setFamilies(families);
    return font;
}

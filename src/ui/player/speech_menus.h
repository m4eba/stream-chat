#ifndef SPEECH_MENUS_H
#define SPEECH_MENUS_H

#include <QString>
#include "core/models/platform_type.h"

class AppMenu;

// Submenus for how speech is recognized in a channel: the detection and the spoken languages
void addSpeechMenus(AppMenu* menu, PlatformType platform, const QString& channelName);

#endif // SPEECH_MENUS_H

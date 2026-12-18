#ifndef APP_FONT_H
#define APP_FONT_H

#include <QFont>

// The font of the whole app. Names a color emoji font as fallback: left to
// itself, Qt may pick a monochrome symbol font that shows newer emoji as boxes.
QFont appFont();

#endif // APP_FONT_H

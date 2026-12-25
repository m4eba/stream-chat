#ifndef TRANSLATE_BUTTON_H
#define TRANSLATE_BUTTON_H

#include <QPushButton>
#include "core/models/platform_type.h"

// Turns the translation of a channel's chat on and off, for the header of its pane
class TranslateButton : public QPushButton {
    Q_OBJECT

public:
    TranslateButton(PlatformType platform, const QString& channelName, QWidget* parent = nullptr);

protected:
    void enterEvent(QEnterEvent* event) override;

private:
    void updateState();

    const PlatformType m_platform;
    const QString m_channelName;
};

#endif // TRANSLATE_BUTTON_H

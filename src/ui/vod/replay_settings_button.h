#ifndef REPLAY_SETTINGS_BUTTON_H
#define REPLAY_SETTINGS_BUTTON_H

#include <QPushButton>
#include "core/models/connection_key.h"

/**
 * Where the chat of a VOD comes from, and how it is kept in time with the picture.
 */
class ReplaySettingsButton : public QPushButton {
    Q_OBJECT

public:
    explicit ReplaySettingsButton(const ConnectionKey& key, QWidget* parent = nullptr);

private:
    void showSettings();

    const ConnectionKey m_key;
};

#endif // REPLAY_SETTINGS_BUTTON_H

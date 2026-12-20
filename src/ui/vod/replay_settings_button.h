#ifndef REPLAY_SETTINGS_BUTTON_H
#define REPLAY_SETTINGS_BUTTON_H

#include <QPushButton>
#include <memory>

class ChatReplay;

/**
 * Where the chat of a VOD comes from, and how it is kept in time with the picture.
 */
class ReplaySettingsButton : public QPushButton {
    Q_OBJECT

public:
    explicit ReplaySettingsButton(const std::shared_ptr<ChatReplay>& replay, QWidget* parent = nullptr);

private:
    void showSettings();

    const std::shared_ptr<ChatReplay> m_replay;
};

#endif // REPLAY_SETTINGS_BUTTON_H

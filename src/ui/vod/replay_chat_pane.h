#ifndef REPLAY_CHAT_PANE_H
#define REPLAY_CHAT_PANE_H

#include <memory>
#include "ui/split/pane_view.h"

class ChatReplay;
class ChatWidget;

/**
 * The chat of a VOD, as it was when the player's picture was taken.
 */
class ReplayChatPane : public PaneView {
    Q_OBJECT

public:
    // The name is the login: logs, translations and emotes are found by it
    ReplayChatPane(const ViewKey& view, const QString& channelName, QWidget* parent = nullptr);

    QList<QWidget*> headerWidgets() override;
    QList<QWidget*> headerActions() override;
    void showControls(bool isShown, int top) override;

private:
    void updateStatus();
    void play();

    const ViewKey m_view;
    const QString m_channelName;
    const std::shared_ptr<ChatReplay> m_replay;
    ChatWidget* m_chat;
};

#endif // REPLAY_CHAT_PANE_H

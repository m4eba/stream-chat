#ifndef REPLAY_CHAT_WIDGET_H
#define REPLAY_CHAT_WIDGET_H

#include "core/models/connection_key.h"
#include "ui/chat_widget.h"

class ChatReplay;

/**
 * The chat of a VOD, as it was when the player's picture was taken.
 */
class ReplayChatWidget : public ChatWidget {
    Q_OBJECT

public:
    // Somebody must have subscribed to the replay of the key already
    ReplayChatWidget(int subscriberId, const ConnectionKey& key, const QString& channelName, QWidget* parent = nullptr);

private:
    void updateStatus();

    ChatReplay* m_replay;
};

#endif // REPLAY_CHAT_WIDGET_H

#include "replay_chat_widget.h"
#include "vod/chat_replay.h"

ReplayChatWidget::ReplayChatWidget(int subscriberId, const ConnectionKey& key, const QString& channelName,
                                   QWidget* parent)
    : ChatWidget(subscriberId, parent)
    , m_replay(ChatReplays::instance()->replay(key))
{
    setReadOnly();
    setChannelName(channelName);
    setPlatform(key.platform);
    connect(m_replay, &ChatReplay::messageAdded, this, &ChatWidget::addMessage);
    connect(m_replay, &ChatReplay::messagesReset, this, [this] { refreshMessages(m_replay->messages()); });
    connect(m_replay, &ChatReplay::messageTranslated, this, &ChatWidget::setTranslation);
    connect(m_replay, &ChatReplay::statusChanged, this, &ReplayChatWidget::updateStatus);
    refreshMessages(m_replay->messages());
    m_replay->start();
    updateStatus();
}

void ReplayChatWidget::updateStatus()
{
    showStatus(m_replay->status());
}

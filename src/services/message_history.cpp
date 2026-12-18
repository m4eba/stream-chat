#include "message_history.h"
#include "chat_tab_manager.h"
#include "database/channel_dao.h"
#include "database/message_dao.h"
#include <QGuiApplication>

namespace {
constexpr int FLUSH_INTERVAL_MS = 2000;
}

MessageHistory* MessageHistory::instance()
{
    static auto* history = new MessageHistory;
    return history;
}

MessageHistory::MessageHistory(QObject* parent)
    : QObject(parent)
{
    m_flushTimer.setInterval(FLUSH_INTERVAL_MS);
    m_flushTimer.setSingleShot(true);
    connect(&m_flushTimer, &QTimer::timeout, this, &MessageHistory::flush);
}

void MessageHistory::start()
{
    auto* tabs = ChatTabManager::instance();
    connect(tabs, &ChatTabManager::messageReceived, this, &MessageHistory::add, Qt::UniqueConnection);
    connect(tabs, &ChatTabManager::eventReceived, this, &MessageHistory::onEvent, Qt::UniqueConnection);
    // Android may end the app in the background without any further notice
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &MessageHistory::flush, Qt::UniqueConnection);
}

void MessageHistory::add(const ConnectionKey& key, const ChatMessage& message)
{
    if (message.id().isEmpty()) return;
    m_pending[key].append(message);
    if (!m_flushTimer.isActive()) m_flushTimer.start();
}

void MessageHistory::flush()
{
    m_flushTimer.stop();
    MessageDao dao;
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it) {
        const int channel = channelDbId(it.key());
        if (channel > 0 && dao.insertMessages(channel, it.value()))
            dao.pruneMessages(channel, MAX_MESSAGES_PER_CHANNEL);
    }
    m_pending.clear();
}

void MessageHistory::onEvent(const ConnectionKey& key, const ChatEventPtr& event)
{
    MessageDao dao;
    if (auto* deleted = dynamic_cast<MessageDeletedEvent*>(event.data())) {
        flush();
        dao.markMessageDeleted(deleted->messageId());
    } else if (auto* timeout = dynamic_cast<TimeoutEvent*>(event.data())) {
        flush();
        dao.markUserMessagesDeleted(channelDbId(key), timeout->userId());
    } else if (auto* ban = dynamic_cast<BanEvent*>(event.data())) {
        flush();
        dao.markUserMessagesDeleted(channelDbId(key), ban->userId());
    }
}

QList<ChatMessage> MessageHistory::messagesBefore(const ConnectionKey& key, const QString& messageId, int limit)
{
    flush();
    const int channel = channelDbId(key);
    if (channel <= 0) return {};
    return MessageDao().getMessagesBefore(channel, messageId, limit);
}

int MessageHistory::channelDbId(const ConnectionKey& key)
{
    return ChannelDao().getChannelByChannelId(key.platform, key.channelId).id;
}

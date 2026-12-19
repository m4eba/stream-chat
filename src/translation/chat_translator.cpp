#include "chat_translator.h"
#include <QCoreApplication>
#include <algorithm>
#include "services/chat_connection_manager.h"
#include "services/chat_logger.h"
#include "services/chat_tab_manager.h"
#include "services/live_filters.h"
#include "services/settings_manager.h"

namespace {

// Without emotes, links and names. Empty if there is nothing to translate
QString translatableText(const ChatMessage& message)
{
    switch (message.messageType()) {
        case MessageType::System:
        case MessageType::Raid:
            return {};
        default:
            break;
    }
    QString text;
    for (const MessageFragment& fragment : message.fragments())
        if (fragment.type == FragmentType::Text) text += fragment.text + ' ';
    text = text.simplified();
    return std::any_of(text.cbegin(), text.cend(), [](QChar c) { return c.isLetter(); }) ? text : QString();
}

}  // namespace

ChatTranslator* ChatTranslator::instance()
{
    static ChatTranslator* instance = new ChatTranslator(qApp);
    return instance;
}

ChatTranslator::ChatTranslator(QObject* parent)
    : QObject(parent)
    , m_queue({1500, 40, 120})
{
    connect(ChatTabManager::instance(), &ChatTabManager::messageReceived, this,
            [this](const ConnectionKey& key, const ChatMessage& message) {
        const ChatConnection* connection = ChatConnectionManager::instance()->getConnection(key);
        if (connection && SettingsManager::instance()->translatesChat(key.platform, connection->channelName))
            add(connection->channelName, message);
    });
    connect(this, &ChatTranslator::messageTranslated, LiveFilters::instance(), &LiveFilters::setTranslation);
    connect(SettingsManager::instance(), &SettingsManager::chatTranslationToggled, this, &ChatTranslator::addRecent);
    connect(&m_queue, &TranslationQueue::translated, this, &ChatTranslator::onTranslated);
    connect(&m_queue, &TranslationQueue::failed, this, [this](const QStringList& ids, const QString& error) {
        for (const QString& id : ids) m_pending.remove(id);
        setError(error);
    });
    connect(qApp, &QCoreApplication::aboutToQuit, &m_queue, &TranslationQueue::clear);
}

void ChatTranslator::add(const QString& channelName, const ChatMessage& message)
{
    const QString text = translatableText(message);
    // Own messages have an id from this app until the chat sends them back
    if (text.isEmpty() || message.id().isEmpty() || message.id().startsWith("sent_")) return;

    // Every account in the chat receives the message
    const QString id = QString("%1:%2:%3").arg(static_cast<int>(message.platform()))
                           .arg(channelName.toLower(), message.id());
    if (m_pending.contains(id)) return;
    m_pending.insert(id, {channelName, message});
    m_queue.add(id, text);
}

void ChatTranslator::addRecent(PlatformType platform, const QString& channelName)
{
    if (!SettingsManager::instance()->translatesChat(platform, channelName)) return;

    auto* connections = ChatConnectionManager::instance();
    for (const ConnectionKey& key : connections->allConnectionKeys()) {
        if (key.platform != platform) continue;
        if (connections->getConnection(key)->channelName.compare(channelName, Qt::CaseInsensitive) != 0) continue;
        const QList<ChatMessage> messages = connections->messages(key);
        for (const ChatMessage& message : messages.mid(qMax(0, messages.size() - RECENT_MESSAGES)))
            if (message.translation().isEmpty() && !message.isRestored()) add(channelName, message);
    }
}

void ChatTranslator::onTranslated(const QString& id, const QString& translation, const QString& language)
{
    setError({});
    const Pending pending = m_pending.take(id);
    if (translation.isEmpty()) return;

    auto* connections = ChatConnectionManager::instance();
    const PlatformType platform = pending.message.platform();
    for (const ConnectionKey& key : connections->allConnectionKeys()) {
        if (key.platform != platform) continue;
        if (connections->getConnection(key)->channelName.compare(pending.channelName, Qt::CaseInsensitive) != 0)
            continue;
        QList<ChatMessage>* messages = connections->mutableMessages(key);
        for (auto it = messages->rbegin(); it != messages->rend(); ++it) {
            if (it->id() != pending.message.id()) continue;
            it->setTranslation(translation);
            emit messageTranslated(key, it->id(), translation);
            break;
        }
    }
    ChatLogger::instance()->logChatTranslation(platform, pending.channelName, pending.message, language,
                                               translation);
}

void ChatTranslator::setError(const QString& error)
{
    if (m_error == error) return;
    m_error = error;
    emit errorChanged();
}

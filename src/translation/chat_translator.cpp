#include "chat_translator.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>
#include "services/chat_connection_manager.h"
#include "services/chat_logger.h"
#include "services/chat_tab_manager.h"
#include "services/live_filters.h"
#include "services/settings_manager.h"

namespace {

// "wwwww" and "wwwwwwww" are the same
QString withoutLongRuns(QString text)
{
    static const QRegularExpression run("(\\p{L})\\1{3,}", QRegularExpression::UseUnicodePropertiesOption);
    return text.replace(run, "\\1\\1\\1");
}

}  // namespace

QString ChatTranslator::translatableText(const ChatMessage& message)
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

ChatTranslator* ChatTranslator::instance()
{
    static ChatTranslator* instance = new ChatTranslator(qApp);
    return instance;
}

ChatTranslator::ChatTranslator(QObject* parent)
    : QObject(parent)
    , m_queue({1500, 20, 40, 0, 4})
{
    connect(ChatTabManager::instance(), &ChatTabManager::messageReceived, this,
            [this](const ConnectionKey& key, const ChatMessage& message) {
        const ChatConnection* connection = ChatConnectionManager::instance()->getConnection(key);
        if (connection && SettingsManager::instance()->translatesChat(key.platform, connection->channelName))
            add(connection->channelName, message);
    });
    connect(this, &ChatTranslator::messageTranslated, LiveFilters::instance(), &LiveFilters::setTranslation);
    connect(SettingsManager::instance(), &SettingsManager::chatTranslationToggled, this, &ChatTranslator::addRecent);
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] { m_translated.clear(); });
    connect(&m_queue, &TranslationQueue::translated, this, &ChatTranslator::onTranslated);
    connect(&m_queue, &TranslationQueue::failed, this, [this](const QStringList& ids, const QString& error) {
        for (const QString& id : ids) m_pending.remove(id);
        setError(error);
    });
    connect(qApp, &QCoreApplication::aboutToQuit, &m_queue, &TranslationQueue::clear);
}

void ChatTranslator::add(const QString& channelName, const ChatMessage& message)
{
    const QString text = withoutLongRuns(translatableText(message));
    // Own messages have an id from this app until the chat sends them back
    if (text.isEmpty() || message.id().isEmpty() || message.id().startsWith("sent_")) return;

    const QString language = SettingsManager::instance()->translationLanguage();
    const auto known = m_translated.constFind(text);
    if (known != m_translated.cend()) {
        if (known->isEmpty()) return;
        // Later, because others don't have the message yet
        QTimer::singleShot(0, this, [this, pending = Pending{channelName, message}, translation = *known, language] {
            setTranslation(pending, translation, language);
        });
        return;
    }

    // With the language, because a running request may still be for another one
    const QString id = language + '\n' + text;
    const bool isRequested = m_pending.contains(id);
    QList<Pending>& pending = m_pending[id];
    // Every account in the chat receives the message
    const bool isPending = std::any_of(pending.cbegin(), pending.cend(), [&](const Pending& other) {
        return other.message.id() == message.id() && other.message.platform() == message.platform();
    });
    if (!isPending) pending.append({channelName, message});
    if (!isRequested) m_queue.add(id, text);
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
    if (language == SettingsManager::instance()->translationLanguage()) {
        if (m_translated.size() >= KEPT_TRANSLATIONS) m_translated.clear();
        m_translated.insert(id.section('\n', 1), translation);
    }
    const QList<Pending> messages = m_pending.take(id);
    if (translation.isEmpty()) return;
    for (const Pending& pending : messages) setTranslation(pending, translation, language);
}

void ChatTranslator::setTranslation(const Pending& pending, const QString& translation, const QString& language)
{
    bool isLogged = false;  // When another account received it
    auto* connections = ChatConnectionManager::instance();
    const PlatformType platform = pending.message.platform();
    for (const ConnectionKey& key : connections->allConnectionKeys()) {
        if (key.platform != platform) continue;
        if (connections->getConnection(key)->channelName.compare(pending.channelName, Qt::CaseInsensitive) != 0)
            continue;
        QList<ChatMessage>* messages = connections->mutableMessages(key);
        for (auto it = messages->rbegin(); it != messages->rend(); ++it) {
            if (it->id() != pending.message.id()) continue;
            if (!it->translation().isEmpty()) {
                isLogged = true;
                break;
            }
            it->setTranslation(translation);
            emit messageTranslated(key, it->id(), translation);
            break;
        }
    }
    if (!isLogged)
        ChatLogger::instance()->logChatTranslation(platform, pending.channelName, pending.message, language,
                                                   translation);
}

void ChatTranslator::setError(const QString& error)
{
    if (m_error == error) return;
    m_error = error;
    emit errorChanged();
}

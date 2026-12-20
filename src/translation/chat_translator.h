#ifndef CHAT_TRANSLATOR_H
#define CHAT_TRANSLATOR_H

#include <QHash>
#include <QObject>
#include "core/models/chat_message.h"
#include "core/models/connection_key.h"
#include "translation_queue.h"

/**
 * Translates the messages of the chats for which it is turned on, see
 * SettingsManager::translatesChat(). Translations are stored in the messages.
 */
class ChatTranslator : public QObject {
    Q_OBJECT

public:
    static ChatTranslator* instance();

    // What went wrong with the last request, empty if nothing
    QString error() const { return m_error; }

signals:
    void messageTranslated(const ConnectionKey& key, const QString& messageId, const QString& translation);
    void errorChanged();

private:
    struct Pending {
        QString channelName;
        ChatMessage message;
    };

    explicit ChatTranslator(QObject* parent = nullptr);

    void add(const QString& channelName, const ChatMessage& message);
    void addRecent(PlatformType platform, const QString& channelName);
    void onTranslated(const QString& id, const QString& translation, const QString& language);
    void setError(const QString& error);

    static constexpr int RECENT_MESSAGES = 20;  // Translated when it is turned on

    TranslationQueue m_queue;
    QHash<QString, Pending> m_pending;
    QString m_error;
};

#endif // CHAT_TRANSLATOR_H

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
 * In huge chats most messages repeat others, so each text is translated only once.
 */
class ChatTranslator : public QObject {
    Q_OBJECT

public:
    static ChatTranslator* instance();

    // What went wrong with the last request, empty if nothing
    QString error() const { return m_error; }
    void setError(const QString& error);

    // Without emotes, links and names. Empty if there is nothing to translate
    static QString translatableText(const ChatMessage& message);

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
    void setTranslation(const Pending& pending, const QString& translation, const QString& language);

    static constexpr int RECENT_MESSAGES = 20;  // Translated when it is turned on

    static constexpr int KEPT_TRANSLATIONS = 5000;

    TranslationQueue m_queue;
    QHash<QString, QList<Pending>> m_pending;  // By language and text
    QHash<QString, QString> m_translated;      // By text, in the current language
    QString m_error;
};

#endif // CHAT_TRANSLATOR_H

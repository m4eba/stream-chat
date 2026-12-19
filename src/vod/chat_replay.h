#ifndef CHAT_REPLAY_H
#define CHAT_REPLAY_H

#include <QHash>
#include <QSet>
#include <QTimer>
#include <deque>
#include <memory>
#include "core/models/connection_key.h"
#include "replay_source.h"
#include "services/settings_manager.h"
#include "translation/translation_queue.h"
#include "vod_session.h"

/**
 * Shows the chat of a VOD again, as far as its player has come. Nothing of it
 * is logged.
 */
class ChatReplay : public QObject {
    Q_OBJECT

public:
    using SourceFactory = std::function<std::unique_ptr<ChatReplaySource>(ReplaySource source, const Vod& vod)>;

    ChatReplay(const ConnectionKey& key, const QString& channelName, SourceFactory factory = {});

    // Gets messages from now on
    void start();
    bool isStarted() const { return m_isStarted; }

    const std::shared_ptr<VodSession>& session() const { return m_session; }
    const QList<ChatMessage>& messages() const { return m_messages; }
    QString status() const;  // Why there is nothing new, empty if everything works

    ReplaySource source() const { return m_sourceKind; }
    void setSource(ReplaySource source);
    double offset() const { return m_offset; }  // Seconds that the messages are shown later
    void setOffset(double seconds);

signals:
    void messageAdded(const ChatMessage& message);
    void messagesReset();  // After a seek, for example
    void messageTranslated(const QString& id, const QString& translation);
    void statusChanged();

private:
    void onSeeked();
    void restart();
    void update();
    void show(ChatMessage message);
    void limitMessages();
    void loadNext();
    void onPage(const ReplayPage& page);
    void translate(const ChatMessage& message);
    void translateRecent();
    void refreshParsed();
    qint64 chatTime() const;

    static constexpr int AHEAD = 20 * 1000;  // Messages are loaded this long before they are shown
    static constexpr int RETRY_DELAY = 5000;
    static constexpr int TRANSLATED_AT_ONCE = 20;
    static constexpr int KEPT_TRANSLATIONS = 2000;
    static constexpr int KEPT_IDS = 20000;

    const ConnectionKey m_key;
    const QString m_channelName;
    const SourceFactory m_factory;
    const std::shared_ptr<VodSession> m_session;

    ReplaySource m_sourceKind;
    double m_offset;
    std::unique_ptr<ChatReplaySource> m_source;
    bool m_isStarted = false;
    bool m_isLoading = false;
    bool m_isFirstPage = true;
    bool m_isComplete = false;
    qint64 m_loadedFrom = 0;
    qint64 m_loadedUntil = 0;
    QTimer m_retryTimer;
    QString m_error;

    QList<ChatMessage> m_messages;       // Shown
    std::deque<ChatMessage> m_upcoming;  // By time
    QSet<QString> m_known;

    TranslationQueue m_translations;
    QHash<QString, QString> m_translated;  // Seeking back must not translate again
};

/**
 * The replays that tabs and windows show. They continue while their tab isn't visible.
 */
class ChatReplays : public QObject {
    Q_OBJECT

public:
    static ChatReplays* instance();
    static void shutdown();  // Must run before QApplication is destroyed

    // Subscribers have the same ids as for live chats
    void subscribe(int subscriber, const ConnectionKey& key, const QString& channelName);
    void unsubscribe(int subscriber, const ConnectionKey& key);
    ChatReplay* replay(const ConnectionKey& key) const;

private:
    struct Entry {
        std::shared_ptr<ChatReplay> replay;
        QSet<int> subscribers;
    };
    ChatReplays() = default;

    static ChatReplays* s_instance;
    QHash<ConnectionKey, Entry> m_replays;
};

#endif // CHAT_REPLAY_H

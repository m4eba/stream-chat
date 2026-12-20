#ifndef LIVE_FILTERS_H
#define LIVE_FILTERS_H

#include <QHash>
#include <QObject>
#include <memory>
#include "core/models/chat_event.h"
#include "core/models/chat_message.h"
#include "core/models/connection_key.h"
#include "core/models/message_matcher.h"

// Collects the messages of the open chats that match a query. Starts with those still in memory.
// Keeps its own copies, so a match stays when its chat drops it or closes.
class LiveFilter : public QObject {
    Q_OBJECT

public:
    struct Match {
        ConnectionKey chat;
        NamedChannel channel;  // The chat may be closed later
        ChatMessage message;
    };

    explicit LiveFilter(const MessageQuery& query);

    const QList<Match>& matches() const { return m_matches; }  // Oldest first
    QDateTime since() const { return m_since; }                // Start of the time it covers

    void addMessage(const ConnectionKey& chat, const ChatMessage& message);
    void addRestoredMessages(const ConnectionKey& chat, const QList<ChatMessage>& messages);
    void applyEvent(const ConnectionKey& chat, const ChatEventPtr& event);
    void reparseMessages(const ConnectionKey& chat);
    void setTranslation(const ConnectionKey& chat, const QString& messageId, const QString& translation);

signals:
    void matched(const LiveFilter::Match& match);
    void translated(const QString& messageId, const QString& translation);  // One of the matches
    void changed();  // Anything but a new match at the end

private:
    bool accepts(const ConnectionKey& chat, const ChatMessage& message) const;
    bool add(const ConnectionKey& chat, const QList<ChatMessage>& messages);  // From any time
    void trim();

    MessageQuery m_query;
    MessageMatcher m_matcher;
    QList<Match> m_matches;
    QDateTime m_since;
};

// Passes the messages of all chats on to the filters in use
class LiveFilters : public QObject {
    Q_OBJECT

public:
    static LiveFilters* instance();

    // The filter with this input, shared by all who hold it. Tabs do as ViewType::session, so it
    // also collects while they aren't shown.
    std::shared_ptr<LiveFilter> get(const QString& input);

    // Open chats that the query covers
    static QList<ConnectionKey> chats(const MessageQuery& query);
    static NamedChannel channel(const ConnectionKey& chat);
    static QList<NamedChannel> openChannels();  // Sorted by name

public slots:
    void addMessage(const ConnectionKey& chat, const ChatMessage& message);
    void addRestoredMessages(const ConnectionKey& chat);  // Its logged messages were loaded
    void applyEvent(const ConnectionKey& chat, const ChatEventPtr& event);
    void reparseMessages(const ConnectionKey& chat);  // Other emotes are known now
    void setTranslation(const ConnectionKey& chat, const QString& messageId, const QString& translation);

private:
    using QObject::QObject;
    QList<std::shared_ptr<LiveFilter>> inUse();

    QHash<QString, std::weak_ptr<LiveFilter>> m_filters;
};

#endif // LIVE_FILTERS_H

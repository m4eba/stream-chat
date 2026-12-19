#ifndef LIVE_FILTERS_H
#define LIVE_FILTERS_H

#include <QHash>
#include <QObject>
#include <QSet>
#include "core/models/chat_event.h"
#include "core/models/chat_message.h"
#include "core/models/connection_key.h"
#include "core/models/message_matcher.h"

// Collects the messages of the open chats that match a filter. Starts with those still in memory.
// Keeps its own copies, so a match stays when its chat drops it or closes, and collects for tabs
// that aren't shown.
class LiveFilters : public QObject {
    Q_OBJECT

public:
    struct Match {
        ConnectionKey chat;
        NamedChannel channel;  // The chat may be closed later
        ChatMessage message;
    };

    static LiveFilters* instance();

    // A filter runs as long as it has subscribers
    void subscribe(int subscriberId, const ConnectionKey& filter);
    void unsubscribe(int subscriberId, const ConnectionKey& filter);

    QList<Match> matches(const ConnectionKey& filter) const;  // Oldest first
    QDateTime since(const ConnectionKey& filter) const;       // Start of the time it covers

    // Open chats that the query covers
    static QList<ConnectionKey> chats(const MessageQuery& query);
    static NamedChannel channel(const ConnectionKey& chat);
    static QList<NamedChannel> openChannels();  // Sorted by name

public slots:
    void addMessage(const ConnectionKey& chat, const ChatMessage& message);
    void addRestoredMessages(const ConnectionKey& chat);  // Its logged messages were loaded
    void applyEvent(const ConnectionKey& chat, const ChatEventPtr& event);
    void reparseMessages(const ConnectionKey& chat);  // Other emotes are known now

signals:
    void matched(const ConnectionKey& filter, const LiveFilters::Match& match);
    void changed(const ConnectionKey& filter);  // Anything but a new match at the end

private:
    struct Filter {
        explicit Filter(const MessageQuery& query) : query(query), matcher(query) {}

        bool accepts(const ConnectionKey& chat, const ChatMessage& message) const;
        bool add(const ConnectionKey& chat, const QList<ChatMessage>& messages);  // From any time
        void trim();

        MessageQuery query;
        MessageMatcher matcher;
        QSet<int> subscribers;
        QList<Match> matches;
        QDateTime since;
    };

    using QObject::QObject;
    static Filter start(const MessageQuery& query);

    QHash<ConnectionKey, Filter> m_filters;
};

#endif // LIVE_FILTERS_H

#ifndef CHAT_MESSAGE_H
#define CHAT_MESSAGE_H

#include <QString>
#include <QDateTime>
#include <QVariant>
#include <QSharedPointer>
#include <QMap>
#include <vector>
#include "chat_user.h"
#include "emote.h"
#include "platform_type.h"

// Stores emote position info from platform-native emotes (Twitch IRC tags, Kick API, etc.)
struct NativeEmotePosition {
    QString emoteId;
    int startPos;
    int endPos;
};

enum class MessageType {
    Chat,
    Action,      // /me messages
    System,
    Subscription,
    Raid,
    Announcement,
    Highlighted,
    Speech       // Said in the stream, without a user
};

enum class FragmentType {
    Text,
    Emote,
    Mention,
    Link
};

struct MessageFragment {
    FragmentType type;
    QString text;
    Emote emote;           // For emote fragments
    QString userId;         // For mention fragments
    QString url;            // For link fragments

    static MessageFragment createText(const QString& text) {
        MessageFragment f;
        f.type = FragmentType::Text;
        f.text = text;
        return f;
    }

    static MessageFragment createEmote(const Emote& emote, const QString& text) {
        MessageFragment f;
        f.type = FragmentType::Emote;
        f.text = text;
        f.emote = emote;
        return f;
    }

    static MessageFragment createMention(const QString& username, const QString& userId = QString()) {
        MessageFragment f;
        f.type = FragmentType::Mention;
        f.text = username;
        f.userId = userId;
        return f;
    }

    static MessageFragment createLink(const QString& url) {
        MessageFragment f;
        f.type = FragmentType::Link;
        f.text = url;
        f.url = url;
        return f;
    }
};

class ChatMessage {
public:
    ChatMessage();
    ChatMessage(const QString& id,
                const QString& channelId,
                const ChatUser& user,
                const QString& rawContent,
                PlatformType platform);

    // A message sent from here, shown before Twitch gave it an ID
    static constexpr const char* SENT_PREFIX = "sent_";
    bool isSentFromHere() const { return m_id.startsWith(QLatin1String(SENT_PREFIX)); }

    QString id() const { return m_id; }
    QString channelId() const { return m_channelId; }
    ChatUser user() const { return m_user; }
    QString rawContent() const { return m_rawContent; }
    PlatformType platform() const { return m_platform; }
    QDateTime timestamp() const { return m_timestamp; }
    QString contextLabel() const { return m_contextLabel; }
    MessageType messageType() const { return m_messageType; }

    std::vector<MessageFragment>& fragments() { return m_fragments; }
    const std::vector<MessageFragment>& fragments() const { return m_fragments; }

    bool isDeleted() const { return m_isDeleted; }
    bool isHighlighted() const { return m_isHighlighted; }
    bool isFirstMessage() const { return m_isFirstMessage; }
    bool isReply() const { return !m_replyToId.isEmpty(); }
    QString replyToId() const { return m_replyToId; }
    QString replyToUsername() const { return m_replyToUsername; }

    void setUser(const ChatUser& user) { m_user = user; }
    void setTimestamp(const QDateTime& dt) { m_timestamp = dt; }
    // Shown in place of the time, for lists that mix days or channels
    void setContextLabel(const QString& label) { m_contextLabel = label; }
    void setMessageType(MessageType type) { m_messageType = type; }
    void setRawContent(const QString& content) { m_rawContent = content; }
    void setFragments(const std::vector<MessageFragment>& fragments) { m_fragments = fragments; }
    void addFragment(const MessageFragment& fragment) { m_fragments.push_back(fragment); }
    void setDeleted(bool deleted) { m_isDeleted = deleted; }
    void setHighlighted(bool highlighted) { m_isHighlighted = highlighted; }
    void setFirstMessage(bool first) { m_isFirstMessage = first; }
    void setReplyTo(const QString& id, const QString& username) {
        m_replyToId = id;
        m_replyToUsername = username;
    }

    // Platform native emotes (Twitch IRC tags, Kick API, etc.)
    const QList<NativeEmotePosition>& nativeEmotes() const { return m_nativeEmotes; }
    void setNativeEmotes(const QList<NativeEmotePosition>& emotes) { m_nativeEmotes = emotes; }

    // Empty without one
    QString translation() const { return m_translation; }
    void setTranslation(const QString& translation) { m_translation = translation; }

    // Loaded from the log of an earlier run. The last one is followed by a divider.
    enum class Restored { No, Yes, Last };
    bool isRestored() const { return m_restored != Restored::No; }
    bool isLastRestored() const { return m_restored == Restored::Last; }
    void setRestored(Restored restored) { m_restored = restored; }

    bool isValid() const { return !m_id.isEmpty(); }

private:
    QString m_id;
    QString m_channelId;
    ChatUser m_user;
    QString m_rawContent;
    PlatformType m_platform = PlatformType::Twitch;
    QDateTime m_timestamp;
    QString m_contextLabel;
    MessageType m_messageType = MessageType::Chat;
    std::vector<MessageFragment> m_fragments;

    bool m_isDeleted = false;
    bool m_isHighlighted = false;
    bool m_isFirstMessage = false;
    QString m_replyToId;
    QString m_replyToUsername;
    QList<NativeEmotePosition> m_nativeEmotes;
    QString m_translation;
    Restored m_restored = Restored::No;
};

using ChatMessagePtr = QSharedPointer<ChatMessage>;

#endif // CHAT_MESSAGE_H

#include "message_matcher.h"
#include <algorithm>

MessageMatcher::MessageMatcher(const MessageQuery& query)
    : m_words(query.words)
{
    for (const QString& name : query.users) m_users.append(MessageQuery::namePattern(name));
    for (const QString& name : query.mentions) {
        // Ends with the name: "@anna," but not "@annabel"
        m_mentions.append(QRegularExpression(
            "@" + QRegularExpression::escape(name).replace("\\*", "[\\w-]*") + "(?!-*\\w)",
            QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption));
    }
}

bool MessageMatcher::matches(const ChatMessage& message) const
{
    const auto isMatch = [](const QString& text) {
        return [text](const QRegularExpression& pattern) { return pattern.match(text).hasMatch(); };
    };
    const ChatUser user = message.user();
    if (!m_users.isEmpty() &&
        std::none_of(m_users.begin(), m_users.end(), isMatch(user.username())) &&
        std::none_of(m_users.begin(), m_users.end(), isMatch(user.displayName()))) return false;
    const auto isTextMatch = [&](const QString& text) {
        return std::all_of(m_words.begin(), m_words.end(), [&](const QString& word) {
                   return text.contains(word, Qt::CaseInsensitive);
               }) &&
               (m_mentions.isEmpty() || std::any_of(m_mentions.begin(), m_mentions.end(), isMatch(text)));
    };
    return isTextMatch(message.rawContent()) ||
           (!message.translation().isEmpty() && isTextMatch(message.translation()));
}

#include "mention_detector.h"
#include "account_manager.h"
#include <algorithm>

MentionDetector::MentionDetector(QObject* parent)
    : QObject(parent)
{
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, &MentionDetector::loadNames);
    loadNames();
}

void MentionDetector::loadNames()
{
    m_names.clear();
    for (const auto& account : AccountManager::instance()->getAllAccounts()) {
        auto& names = m_names[account.platform];
        for (const auto& name : {account.username, account.displayName})
            if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive)) names.append(name);
    }
}

bool MentionDetector::isOwn(const ChatMessage& message) const
{
    const auto names = m_names.value(message.platform());
    return names.contains(message.user().username(), Qt::CaseInsensitive)
        || names.contains(message.user().displayName(), Qt::CaseInsensitive);
}

bool MentionDetector::isMention(const ChatMessage& message) const
{
    const auto names = m_names.value(message.platform());
    return std::any_of(names.begin(), names.end(), [&message](const QString& name) {
        return message.replyToUsername().compare(name, Qt::CaseInsensitive) == 0
            || containsName(message.rawContent(), name);
    });
}

bool MentionDetector::containsName(const QString& text, const QString& name)
{
    auto isPartOfName = [&text](int position) {
        return position >= 0 && position < text.size()
            && (text[position].isLetterOrNumber() || text[position] == '_');
    };
    for (int at = text.indexOf(name, 0, Qt::CaseInsensitive); at >= 0;
         at = text.indexOf(name, at + 1, Qt::CaseInsensitive)) {
        if (!isPartOfName(at - 1) && !isPartOfName(at + name.size())) return true;
    }
    return false;
}

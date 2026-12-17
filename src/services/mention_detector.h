#ifndef MENTION_DETECTOR_H
#define MENTION_DETECTOR_H

#include <QHash>
#include <QObject>
#include <QStringList>
#include "core/models/chat_message.h"

// Recognizes messages that are written by, or address, one of the user's accounts
class MentionDetector : public QObject {
    Q_OBJECT

public:
    explicit MentionDetector(QObject* parent = nullptr);

    bool isOwn(const ChatMessage& message) const;
    bool isMention(const ChatMessage& message) const;

    // True if the text contains the name as a whole word, with or without "@"
    static bool containsName(const QString& text, const QString& name);

private:
    void loadNames();
    QHash<PlatformType, QStringList> m_names;
};

#endif // MENTION_DETECTOR_H

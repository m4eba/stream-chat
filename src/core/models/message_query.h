#ifndef MESSAGE_QUERY_H
#define MESSAGE_QUERY_H

#include <QDateTime>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <optional>
#include <utility>
#include "platform_type.h"
#include "view_key.h"

// Channel by its name instead of its ID
struct NamedChannel {
    PlatformType platform = PlatformType::Twitch;
    QString name;  // Lower case

    bool operator==(const NamedChannel& other) const {
        return platform == other.platform && name == other.name;
    }
};

// Search in the saved chat logs, or live filter over the open chats, as typed into the pane:
//   keyboard "loud switch" from:anna in:alpha in:bravo after:2026-03-01
// Messages need every word. Several values for from, in, mentions or type mean any of them, and "*"
// in names stands for any characters. Of the dates only the last of each kind counts. Dates and
// types only work in a search: a filter has no older messages to go through, and only those of chats.
struct MessageQuery {
    enum class Kind { Search, Filter };

    // A word, or a modifier like from:anna. The quotes of "two words" are not part of the value.
    struct Token {
        int start = 0;
        int end = 0;
        QString key;  // Empty for a word
        QString value;
        bool isUnclosed = false;  // Its closing quote is missing
    };
    using Period = std::pair<QDateTime, QDateTime>;  // Without the end

    MessageQuery() = default;
    explicit MessageQuery(const QString& input, Kind kind = Kind::Search);

    Kind kind = Kind::Search;
    QString input;
    QStringList words;     // Parts of the message, any case
    QStringList users;     // Login or display names, any case
    QStringList mentions;  // Names without the @
    QStringList channels;  // "alpha" on any platform, or "kick/alpha"
    QStringList types;     // "chat" or "speech", both without any
    QString after;
    QString before;
    QString during;

    bool isBlank() const;
    bool hasDates() const;

    static QList<Token> tokens(const QString& input);
    static QString modifier(const QString& key, const QString& value);  // from:anna or in:"two words"
    // The query with this value instead of all others of the modifier
    MessageQuery withModifier(const QString& key, const QString& value) const;

    bool includesChannel(const NamedChannel& channel) const;
    bool includesChat() const;
    bool includesSpeech() const;  // Has neither a user nor mentions, so not if the query needs them

    // "today", "yesterday", "24h", "7d", "2w", "2026", "2026-03", "2026-03-01" or "2026-03-01T14:30"
    static std::optional<Period> parsePeriod(const QString& value, const QDateTime& now);
    QString invalidDate() const;  // The first date that can't be read, if any
    // Time range of all dates together. An invalid side is open.
    Period bounds(const QDateTime& now) const;

    QString title() const;
    QString shortTitle() const;  // Fits a tab

    // What a pane with this query shows
    static constexpr const char* SEARCH_VIEW = "search";
    static constexpr const char* FILTER_VIEW = "filter";
    ViewKey view() const { return {kind == Kind::Filter ? FILTER_VIEW : SEARCH_VIEW, {}, input}; }

    // Matches a whole name, any case, where "*" stands for any characters
    static QRegularExpression namePattern(const QString& name);
};

#endif // MESSAGE_QUERY_H

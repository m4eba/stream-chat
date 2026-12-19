#include "message_query.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace {

constexpr int SHORT_TITLE_LENGTH = 20;

// Position after "from:" and the like, or -1
int modifierEnd(const QString& input, int start)
{
    static const QRegularExpression key("\\G(?:from|in|mentions|after|before|during):",
                                        QRegularExpression::CaseInsensitiveOption);
    const auto match = key.match(input, start);
    return match.hasMatch() ? match.capturedEnd() : -1;
}

int skipSpaces(const QString& input, int position)
{
    while (position < input.size() && input[position].isSpace()) ++position;
    return position;
}

} // namespace

MessageQuery::MessageQuery(const QString& typed, Kind kind)
    : kind(kind)
    , input(typed.trimmed())
{
    for (const Token& token : tokens(input)) {
        QString value = token.value.trimmed();
        if (token.key == "from" || token.key == "mentions") while (value.startsWith('@')) value.remove(0, 1);
        if (token.key == "in" && value.startsWith('#')) value.remove(0, 1);
        if (value.isEmpty()) continue;
        if (token.key.isEmpty()) words.append(value);
        else if (token.key == "from") users.append(value);
        else if (token.key == "mentions") mentions.append(value);
        else if (token.key == "in") channels.append(value);
        else if (token.key == "after") after = value;
        else if (token.key == "before") before = value;
        else if (token.key == "during") during = value;
    }
}

bool MessageQuery::isBlank() const
{
    return words.isEmpty() && users.isEmpty() && mentions.isEmpty() && channels.isEmpty() && !hasDates();
}

bool MessageQuery::hasDates() const { return !after.isEmpty() || !before.isEmpty() || !during.isEmpty(); }

QList<MessageQuery::Token> MessageQuery::tokens(const QString& input)
{
    QList<Token> tokens;
    for (int i = skipSpaces(input, 0); i < input.size(); i = skipSpaces(input, i)) {
        Token token;
        token.start = i;
        const int keyEnd = modifierEnd(input, i);
        if (keyEnd >= 0) {
            token.key = input.mid(i, keyEnd - i - 1).toLower();
            // "from: anna" means the same as "from:anna"
            i = skipSpaces(input, keyEnd);
            if (i >= input.size() || (i > keyEnd && modifierEnd(input, i) >= 0)) {
                token.end = i >= input.size() ? i : keyEnd;
                tokens.append(token);
                continue;
            }
        }
        const bool quoted = input[i] == '"';
        const int valueStart = quoted ? ++i : i;
        while (i < input.size() && (quoted ? input[i] != '"' : !input[i].isSpace())) ++i;
        token.value = input.mid(valueStart, i - valueStart);
        token.isUnclosed = quoted && i >= input.size();
        if (quoted && i < input.size()) ++i;
        token.end = i;
        tokens.append(token);
    }
    return tokens;
}

QString MessageQuery::modifier(const QString& key, const QString& value)
{
    QString clean = value;
    clean.remove('"');
    const bool hasSpace = std::any_of(clean.begin(), clean.end(), [](QChar c) { return c.isSpace(); });
    return key + (hasSpace ? ":\"" + clean + '"' : ':' + clean);
}

MessageQuery MessageQuery::withModifier(const QString& key, const QString& value) const
{
    QStringList parts;
    for (const Token& token : tokens(input))
        if (token.key != key)
            parts.append(input.mid(token.start, token.end - token.start).trimmed() + (token.isUnclosed ? "\"" : ""));
    parts.append(modifier(key, value));
    return MessageQuery(parts.join(' '), kind);
}

QRegularExpression MessageQuery::namePattern(const QString& name)
{
    return QRegularExpression(
        QRegularExpression::anchoredPattern(QRegularExpression::escape(name).replace("\\*", ".*")),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
}

bool MessageQuery::includesChannel(const NamedChannel& channel) const
{
    const QString fullName = (channel.platform == PlatformType::Kick ? "kick/" : "twitch/") + channel.name;
    return channels.isEmpty() || std::any_of(channels.begin(), channels.end(), [&](const QString& wanted) {
        return namePattern(wanted).match(wanted.contains('/') ? fullName : channel.name).hasMatch();
    });
}

std::optional<MessageQuery::Period> MessageQuery::parsePeriod(const QString& value, const QDateTime& now)
{
    const auto days = [](const QDate& first, const QDate& end) { return Period{first.startOfDay(), end.startOfDay()}; };
    const QString text = value.trimmed().toLower();
    const QDate today = now.date();
    if (text == "today") return days(today, today.addDays(1));
    if (text == "yesterday") return days(today.addDays(-1), today);

    static const QRegularExpression ago("^(\\d{1,4})([hdw])$");
    if (const auto match = ago.match(text); match.hasMatch()) {
        const int count = match.captured(1).toInt();
        const QString unit = match.captured(2);
        if (unit == "h") return Period{now.addSecs(-3600LL * count), now};
        return Period{now.addDays(-count * (unit == "w" ? 7 : 1)), now};
    }
    if (const auto date = QDate::fromString(text, "yyyy-M-d"); date.isValid()) return days(date, date.addDays(1));
    if (const auto month = QDate::fromString(text, "yyyy-M"); month.isValid()) return days(month, month.addMonths(1));
    if (const auto year = QDate::fromString(text, "yyyy"); year.isValid()) return days(year, year.addYears(1));
    for (const QString format : {"yyyy-M-d't'H:mm", "yyyy-M-d H:mm"})
        if (const auto minute = QDateTime::fromString(text, format); minute.isValid())
            return Period{minute, minute.addSecs(60)};
    return std::nullopt;
}

QString MessageQuery::invalidDate() const
{
    for (const QString& value : {after, before, during})
        if (!value.isEmpty() && !parsePeriod(value, QDateTime::currentDateTime())) return value;
    return {};
}

MessageQuery::Period MessageQuery::bounds(const QDateTime& now) const
{
    auto [from, to] = parsePeriod(during, now).value_or(Period{});
    if (const auto start = parsePeriod(after, now))
        if (!from.isValid() || start->first > from) from = start->first;
    if (const auto end = parsePeriod(before, now))
        if (!to.isValid() || end->first < to) to = end->first;
    return {from, to};
}

QString MessageQuery::title() const
{
    QStringList parts;
    for (const QString& user : users) parts.append("@" + user);
    parts += words;
    const auto add = [&](const QString& key, const QStringList& values) {
        for (const QString& value : values) if (!value.isEmpty()) parts.append(key + ":" + value);
    };
    add("mentions", mentions);
    add("in", channels);
    add("after", {after});
    add("before", {before});
    add("during", {during});
    if (parts.isEmpty()) return kind == Kind::Filter ? "All open chats" : "Search";
    return parts.join(' ');
}

QString MessageQuery::shortTitle() const
{
    const QString full = title();
    if (full.size() <= SHORT_TITLE_LENGTH) return full;
    return full.left(SHORT_TITLE_LENGTH - 1).trimmed() + QChar(0x2026);
}

ConnectionKey MessageQuery::toKey() const
{
    QJsonObject json;
    if (!input.isEmpty()) json["input"] = input;
    ConnectionKey key;
    const QString prefix = kind == Kind::Filter ? ConnectionKey::FILTER_PREFIX : ConnectionKey::SEARCH_PREFIX;
    key.channelId = prefix + QString::fromLatin1(
        QJsonDocument(json).toJson(QJsonDocument::Compact)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    return key;
}

MessageQuery MessageQuery::fromKey(const ConnectionKey& key)
{
    if (!key.isQuery()) return {};
    const auto encoded = key.channelId.mid(key.channelId.indexOf('/') + 1).toLatin1();
    return MessageQuery(QJsonDocument::fromJson(
        QByteArray::fromBase64(encoded, QByteArray::Base64UrlEncoding)).object()["input"].toString(),
        key.isFilter() ? Kind::Filter : Kind::Search);
}

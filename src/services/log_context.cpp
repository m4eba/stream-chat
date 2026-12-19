#include "log_context.h"
#include <QDebug>
#include <QFile>
#include <algorithm>
#include <cstring>

namespace {

constexpr qint64 SEARCH_STEP = 8 * 1024;
constexpr int MAX_GAP_SECONDS = 30 * 60;

QString nameOf(const ChatMessage& message)
{
    const ChatUser user = message.user();
    return user.displayName().isEmpty() ? user.username() : user.displayName();
}

// The plain log doesn't have the ID of a message, so go by what it does have
bool isSameMessage(const LogEntry& a, const LogEntry& b)
{
    if (a.message.id() == b.message.id()) return true;
    if (a.fromRawLog == b.fromRawLog || !(a.channel == b.channel)) return false;
    const auto oneLine = [](QString text) { return text.replace('\n', ' ').replace('\r', ' '); };
    return a.message.timestamp().toSecsSinceEpoch() == b.message.timestamp().toSecsSinceEpoch() &&
           nameOf(a.message) == nameOf(b.message) &&
           oneLine(a.message.rawContent()) == oneLine(b.message.rawContent());
}

qsizetype find(const QList<LogEntry>& list, const LogEntry& entry)
{
    const auto it = std::find_if(list.begin(), list.end(), [&](const LogEntry& other) { return isSameMessage(other, entry); });
    return it == list.end() ? -1 : it - list.begin();
}

class LogWindow {
public:
    LogWindow(const LogFile& logFile, const KickBadges& kickBadges)
        : m_logFile(logFile), m_kickBadges(kickBadges), m_file(logFile.path)
    {
        if (!m_file.open(QIODevice::ReadOnly) || m_file.size() == 0) return;
        m_data = reinterpret_cast<const char*>(m_file.map(0, m_file.size()));
        if (m_data) m_size = m_file.size();
        else qWarning() << "Cannot read chat log" << logFile.path << m_file.errorString();
    }

    // At least count messages on each side of the anchor, if there are as many
    QList<LogEntry> around(const LogEntry& anchor, int count) const
    {
        const qint64 second = anchor.message.timestamp().toSecsSinceEpoch();
        const qint64 middle = findTime(second);

        QList<LogEntry> entries;
        for (qint64 end = middle; end > 0 && entries.size() < count;) {
            qint64 start = end - 1;
            while (start > 0 && m_data[start - 1] != '\n') --start;
            if (const auto entry = parse(start, end)) entries.prepend(*entry);
            end = start;
        }
        int after = 0;
        for (qint64 start = middle; start < m_size && after < count;) {
            const qint64 end = lineEnd(start);
            if (const auto entry = parse(start, end)) {
                entries.append(*entry);
                if (isSameMessage(*entry, anchor)) after = 0;
                else if (entry->message.timestamp().toSecsSinceEpoch() > second) ++after;
            }
            start = end;
        }
        return entries;
    }

private:
    qint64 lineEnd(qint64 start) const  // Behind the newline
    {
        const void* newline = std::memchr(m_data + start, '\n', m_size - start);
        return newline ? static_cast<const char*>(newline) - m_data + 1 : m_size;
    }

    std::optional<LogEntry> parse(qint64 start, qint64 end) const
    {
        while (end > start && (m_data[end - 1] == '\n' || m_data[end - 1] == '\r')) --end;
        return parseLogLine(QByteArray::fromRawData(m_data + start, end - start), m_logFile, start, m_kickBadges);
    }

    // Start of a line a little before the first message of this second. The file is in order of
    // time, so halve it until the rest is short.
    qint64 findTime(qint64 second) const
    {
        qint64 low = 0, high = m_size;
        while (high - low > SEARCH_STEP) {
            const qint64 middle = low + (high - low) / 2;
            std::optional<LogEntry> entry;
            qint64 end = lineEnd(middle);
            for (qint64 start = end; start < high && !entry; start = end) {
                end = lineEnd(start);
                entry = parse(start, end);
            }
            if (entry && entry->message.timestamp().toSecsSinceEpoch() < second) low = end;
            else high = middle;
        }
        return low;
    }

    const LogFile m_logFile;
    const KickBadges& m_kickBadges;
    QFile m_file;
    const char* m_data = nullptr;
    qint64 m_size = 0;
};

} // namespace

LogContext findLogContext(const LogEntry& anchor, int count, const QString& chatLogPath,
                          const QString& rawLogPath, const KickBadges& kickBadges)
{
    const QDateTime time = anchor.message.timestamp().toLocalTime();
    auto files = logFiles(anchor.channel, chatLogPath, rawLogPath);
    files.removeIf([&](const LogFile& file) { return qAbs(file.date.daysTo(time.date())) > 1; });
    std::stable_sort(files.begin(), files.end(), [](const LogFile& a, const LogFile& b) { return a.date < b.date; });
    QList<LogEntry> found;
    for (const auto& file : files) found += LogWindow(file, kickBadges).around(anchor, count);

    found = mergeLogs(found);

    qsizetype before = find(found, anchor);
    qsizetype after = before + 1;
    if (before < 0) {
        // Not in the log itself, like an own message if only the raw log is on. Without any logging
        // at that time there can still be messages from some other time.
        found.removeIf([&](const LogEntry& entry) {
            return qAbs(entry.message.timestamp().secsTo(time)) > MAX_GAP_SECONDS;
        });
        before = after = std::count_if(found.begin(), found.end(), [&](const LogEntry& entry) {
            return entry.message.timestamp() <= time;
        });
    }
    const qsizetype start = qMax<qsizetype>(0, before - count);
    return {found.mid(start, before - start), found.mid(after, count)};
}

void insertLogContext(QList<LogEntry>& list, qsizetype index, const LogContext& context)
{
    qsizetype position = index;
    for (const auto& entry : context.after) {
        if (const auto known = find(list, entry); known >= 0) {
            position = qMax(position, known);
            continue;
        }
        while (position + 1 < list.size() && list[position + 1].message.timestamp() < entry.message.timestamp()) ++position;
        list.insert(++position, entry);
    }
    position = index;
    for (auto it = context.before.rbegin(); it != context.before.rend(); ++it) {
        if (const auto known = find(list, *it); known >= 0) {
            position = qMin(position, known);
            continue;
        }
        while (position > 0 && list[position - 1].message.timestamp() > it->message.timestamp()) --position;
        list.insert(position, *it);
    }
}

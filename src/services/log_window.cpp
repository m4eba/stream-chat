#include "log_window.h"
#include <QDebug>
#include <cstring>

namespace {

constexpr qint64 SEARCH_STEP = 8 * 1024;
constexpr qint64 SHORT_SEARCH_STEP = 1024;
constexpr int DISORDER_SECONDS = 5;  // Messages are logged as they arrive

} // namespace

LogWindow::LogWindow(const LogFile& logFile, const KickBadges& kickBadges)
    : m_logFile(logFile), m_kickBadges(kickBadges), m_file(logFile.path)
{
    if (!m_file.open(QIODevice::ReadOnly) || m_file.size() == 0) return;
    m_data = reinterpret_cast<const char*>(m_file.map(0, m_file.size()));
    if (m_data) m_size = m_file.size();
    else qWarning() << "Cannot read chat log" << logFile.path << m_file.errorString();
}

QList<LogEntry> LogWindow::around(const LogEntry& anchor, int count) const
{
    const qint64 second = anchor.message.timestamp().toSecsSinceEpoch();
    const qint64 middle = findTime(second, SEARCH_STEP);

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
            if (isSameEntry(*entry, anchor)) after = 0;
            else if (entry->message.timestamp().toSecsSinceEpoch() > second) ++after;
        }
        start = end;
    }
    return entries;
}

QList<LogEntry> LogWindow::at(qint64 second) const
{
    QList<LogEntry> entries;
    for (qint64 start = findTime(second - DISORDER_SECONDS, SHORT_SEARCH_STEP); start < m_size;) {
        const qint64 end = lineEnd(start);
        if (const auto entry = parse(start, end)) {
            const qint64 found = entry->message.timestamp().toSecsSinceEpoch();
            if (found > second + DISORDER_SECONDS) break;
            if (found == second) entries.append(*entry);
        }
        start = end;
    }
    return entries;
}

qint64 LogWindow::lineEnd(qint64 start) const
{
    const void* newline = std::memchr(m_data + start, '\n', m_size - start);
    return newline ? static_cast<const char*>(newline) - m_data + 1 : m_size;
}

std::optional<LogEntry> LogWindow::parse(qint64 start, qint64 end) const
{
    while (end > start && (m_data[end - 1] == '\n' || m_data[end - 1] == '\r')) --end;
    return parseLogLine(QByteArray::fromRawData(m_data + start, end - start), m_logFile, start, m_kickBadges);
}

// Start of a line a little before the first message of this second. The file is in order of
// time, so halve it until the rest is short.
qint64 LogWindow::findTime(qint64 second, qint64 step) const
{
    qint64 low = 0, high = m_size;
    while (high - low > step) {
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

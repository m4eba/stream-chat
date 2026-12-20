#include "chat_log_search.h"
#include "core/models/message_matcher.h"
#include "log_translations.h"
#include <QFile>
#include <QMap>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cstring>

namespace {

constexpr qint64 BLOCK_SIZE = 4 * 1024 * 1024;
constexpr int MAX_DAYS_AT_ONCE = 16;

// Case-insensitive search for an ASCII word in raw bytes (Boyer-Moore-Horspool)
class ByteFinder {
public:
    explicit ByteFinder(const QByteArray& word) : m_word(word.toLower())
    {
        const auto length = m_word.size();
        m_skip.fill(length);
        for (qsizetype i = 0; i + 1 < length; ++i) {
            const auto c = static_cast<unsigned char>(m_word[i]);
            m_skip[c] = length - 1 - i;
            if (c >= 'a' && c <= 'z') m_skip[c - 32] = length - 1 - i;
        }
    }

    qsizetype size() const { return m_word.size(); }

    const char* find(const char* begin, const char* end) const
    {
        const auto length = m_word.size();
        const char* word = m_word.constData();
        while (end - begin >= length) {
            qsizetype i = length - 1;
            while (i >= 0 && lower(begin[i]) == word[i]) --i;
            if (i < 0) return begin;
            begin += m_skip[static_cast<unsigned char>(begin[length - 1])];
        }
        return nullptr;
    }

private:
    static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

    QByteArray m_word;
    std::array<qsizetype, 256> m_skip;
};

class Matcher {
public:
    explicit Matcher(const MessageQuery& query) : m_content(query)
    {
        std::tie(m_from, m_to) = query.bounds(QDateTime::currentDateTime());
        addFinders(query.users);
        addFinders(query.mentions);
        for (const QString& word : query.words) addFinders({word});
        // The group that is expected to skip the most goes first
        std::sort(m_finders.begin(), m_finders.end(), [](const auto& a, const auto& b) {
            return shortest(a) > shortest(b);
        });
    }

    bool includesDate(const QDate& date) const
    {
        // The file a message is in can be off by a day from its own time
        return (!m_from.isValid() || date.addDays(1) >= m_from.date()) &&
               (!m_to.isValid() || date.addDays(-1) <= m_to.date());
    }

    // Walks over the lines of a block that may match
    class Lines {
    public:
        Lines(const Matcher& matcher, const char* begin, const char* end)
            : m_groups(matcher.m_finders), m_position(begin), m_end(end)
        {
            if (m_groups.isEmpty()) return;
            for (const auto& finder : m_groups.first()) m_hits.append(finder.find(begin, end));
        }

        // Next line as a [line, lineEnd) range
        bool next(const char*& line, const char*& lineEnd)
        {
            while (m_position < m_end) {
                line = m_position;
                if (!m_groups.isEmpty()) {
                    const char* hit = nextHit();
                    if (!hit) return false;
                    while (hit > m_position && hit[-1] != '\n') --hit;
                    line = hit;
                }
                const auto* newline = static_cast<const char*>(std::memchr(line, '\n', m_end - line));
                lineEnd = newline ? newline : m_end;
                m_position = lineEnd + 1;
                if (std::all_of(m_groups.begin() + qMin<qsizetype>(1, m_groups.size()), m_groups.end(),
                                [&](const QList<ByteFinder>& group) {
                        return std::any_of(group.begin(), group.end(), [&](const ByteFinder& finder) {
                            return finder.find(line, lineEnd) != nullptr;
                        });
                    })) return true;
            }
            return false;
        }

    private:
        const char* nextHit()
        {
            const char* nearest = nullptr;
            for (qsizetype i = 0; i < m_hits.size(); ++i) {
                if (m_hits[i] && m_hits[i] < m_position) m_hits[i] = m_groups.first()[i].find(m_position, m_end);
                if (m_hits[i] && (!nearest || m_hits[i] < nearest)) nearest = m_hits[i];
            }
            return nearest;
        }

        const QList<QList<ByteFinder>>& m_groups;
        QList<const char*> m_hits;  // Next one for each finder of the first group
        const char* m_position;
        const char* m_end;
    };

    bool matches(const ChatMessage& message) const
    {
        if (!m_content.matches(message)) return false;
        return (!m_from.isValid() || message.timestamp() >= m_from) &&
               (!m_to.isValid() || message.timestamp() < m_to);
    }

private:
    // Lines need at least one of the values. Raw logs escape some characters and wrap emote names,
    // so only whole ASCII words are certain to be in the file as typed. Without one, at least the
    // first other character has to be there: in either case, or escaped in Kick's JSON.
    void addFinders(const QStringList& values)
    {
        QList<ByteFinder> group;
        for (const QString& value : values) {
            const QByteArray word = longestAsciiWord(value);
            if (!word.isEmpty()) {
                group.append(ByteFinder(word));
                continue;
            }
            const auto it = std::find_if(value.begin(), value.end(), [](QChar c) { return c.unicode() >= 128; });
            if (it == value.end()) return;  // Could be in any line
            const QString letter = value.mid(it - value.begin(), it->isHighSurrogate() ? 2 : 1);
            for (const QString& form : {letter.toLower(), letter.toUpper(), QString("\\u")})
                group.append(ByteFinder(form.toUtf8()));
        }
        if (!group.isEmpty()) m_finders.append(group);
    }

    static qsizetype shortest(const QList<ByteFinder>& group)
    {
        return std::min_element(group.begin(), group.end(), [](const ByteFinder& a, const ByteFinder& b) {
            return a.size() < b.size();
        })->size();
    }

    static QByteArray longestAsciiWord(const QString& text)
    {
        QByteArray longest, current;
        for (const QChar c : text) {
            if (c.unicode() < 128 && c.isLetterOrNumber()) {
                current.append(c.toLatin1());
                if (current.size() > longest.size()) longest = current;
            } else {
                current.clear();
            }
        }
        return longest;
    }

    MessageMatcher m_content;
    QDateTime m_from;
    QDateTime m_to;
    QList<QList<ByteFinder>> m_finders;  // A line needs one of each group
};

// Start of the last block of whole lines that ends at end
qint64 blockStart(const char* data, qint64 end)
{
    for (qint64 size = BLOCK_SIZE; size < end; size *= 2) {
        const void* newline = std::memchr(data + end - size, '\n', size - 1);
        if (newline) return static_cast<const char*>(newline) - data + 1;
    }
    return 0;
}

QList<LogEntry> scanFile(const LogFile& logFile, const Matcher& matcher, const LogSearchRequest& request,
                         const std::atomic_bool& cancelled)
{
    QFile file(logFile.path);
    if (!file.open(QIODevice::ReadOnly) || file.size() == 0) return {};
    const qint64 size = file.size();
    const auto* data = reinterpret_cast<const char*>(file.map(0, size));
    if (!data) {
        qWarning() << "Cannot read chat log" << logFile.path << file.errorString();
        return {};
    }

    // Newest block first, so a common word doesn't need the whole file
    QList<LogEntry> entries;
    for (qint64 end = size; end > 0 && entries.size() <= request.limit && !cancelled;) {
        const qint64 start = blockStart(data, end);
        QList<LogEntry> block;
        Matcher::Lines lines(matcher, data + start, data + end);
        const char* line = nullptr;
        const char* lineEnd = nullptr;
        while (lines.next(line, lineEnd)) {
            auto bytes = QByteArray::fromRawData(line, lineEnd - line);
            if (bytes.endsWith('\r')) bytes.chop(1);
            const auto entry = parseLogLine(bytes, logFile, line - data, request.kickBadges);
            if (entry && matcher.matches(entry->message)) block.append(*entry);
        }
        entries = block + entries;
        end = start;
    }
    return entries;
}

struct LogDay {
    QList<LogFile> originals;
    QList<LogFile> translations;
};

QMap<QDate, LogDay> findLogFiles(const LogSearchRequest& request, const Matcher& matcher)
{
    auto channels = loggedChannels(request.paths);
    channels.removeIf([&](const NamedChannel& channel) { return !request.query.includesChannel(channel); });
    QMap<QDate, LogDay> days;
    for (const auto& channel : channels) {
        for (const auto& file : logFiles(channel, request.paths)) {
            const bool isWanted = file.kind == LogFile::Kind::Speech ? request.query.includesSpeech()
                                                                     : request.query.includesChat();
            if (!isWanted || !matcher.includesDate(file.date)) continue;
            auto& day = days[file.date];
            (file.language.isEmpty() ? day.originals : day.translations).append(file);
        }
    }
    return days;
}

struct Scan {
    LogFile file;
    QList<LogFile> originals;  // If the file has translations
};

// A translation only has to be read for the words in it, everything else also is in its original
QList<Scan> scansOf(const LogDay& day, const MessageQuery& query)
{
    QList<Scan> scans;
    for (const auto& file : day.originals) scans.append({file, {}});
    if (query.words.isEmpty() && query.mentions.isEmpty()) return scans;
    for (const auto& file : day.translations) {
        QList<LogFile> originals;
        for (const auto& original : day.originals)
            if (original.kind == file.kind && original.channel == file.channel) originals.append(original);
        scans.append({file, originals});
    }
    return scans;
}

} // namespace

LogSearchResult searchChatLogs(const LogSearchRequest& request, const std::atomic_bool& cancelled)
{
    const Matcher matcher(request.query);
    auto days = findLogFiles(request, matcher);

    // Newest day first. Take more days at a time the longer nothing fills the limit.
    LogSearchResult result;
    QList<LogFile> translations;
    for (int batch = 1; !days.isEmpty() && result.entries.size() <= request.limit && !cancelled;
         batch = qMin(batch * 2, MAX_DAYS_AT_ONCE)) {
        QList<Scan> scans;
        for (int i = 0; i < batch && !days.isEmpty(); ++i) {
            const LogDay day = days.take(days.lastKey());
            scans += scansOf(day, request.query);
            translations += day.translations;
        }

        const auto found = QtConcurrent::blockingMapped<QList<QList<LogEntry>>>(scans, [&](const Scan& scan) {
            auto entries = scanFile(scan.file, matcher, request, cancelled);
            if (scan.file.language.isEmpty()) return entries;
            // One more than the limit, to know that there are older ones
            entries = mergeLogs(entries);
            if (entries.size() > request.limit) entries.remove(0, entries.size() - request.limit - 1);
            return originalsOf(entries, scan.file, scan.originals, request.kickBadges);
        });
        QMap<QDate, QList<LogEntry>> byDay;
        for (qsizetype i = 0; i < scans.size(); ++i) byDay[scans[i].file.date] += found[i];
        while (!byDay.isEmpty()) result.entries = mergeLogs(byDay.take(byDay.lastKey())) + result.entries;
    }

    if (result.entries.size() > request.limit) {
        result.entries = result.entries.mid(result.entries.size() - request.limit);
        result.limited = true;
    }
    addTranslations(result.entries, translations);
    return result;
}

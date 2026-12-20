#include "log_translations.h"
#include "log_window.h"
#include <QDebug>
#include <QFile>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace {

// What an original and its translation have in common
QString identity(const ChatMessage& message)
{
    const QDateTime time = message.timestamp().toLocalTime();
    return message.messageType() == MessageType::Speech ? time.toString("HH:mm:ss.zzz")
                                                        : time.toString("HH:mm:ss ") + message.user().shownName();
}

// Speech that already was in the language is in both files
void setTranslation(ChatMessage& message, const QString& translation)
{
    if (translation != message.rawContent()) message.setTranslation(translation);
}

class TranslationFile {
public:
    explicit TranslationFile(const LogFile& logFile) : m_logFile(logFile)
    {
        QFile file(logFile.path);
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "Cannot read translations" << logFile.path << file.errorString();
            return;
        }
        m_data = file.readAll();
        const char* data = m_data.constData();
        const char* const dataEnd = data + m_data.size();
        for (const char* line = data; line < dataEnd;) {
            const auto* newline = static_cast<const char*>(std::memchr(line, '\n', dataEnd - line));
            const char* end = newline ? newline : dataEnd;
            if (end - line > 9 && *line == '[') m_lines.push_back({secondOf(line + 1), line - data, end - line});
            line = end + 1;
        }
        std::stable_sort(m_lines.begin(), m_lines.end(), [](const Line& a, const Line& b) { return a.second < b.second; });
    }

    // Several if the user wrote more than one message in that second
    QList<ChatMessage> of(const ChatMessage& message) const
    {
        const int second = QTime(0, 0).secsTo(message.timestamp().toLocalTime().time());
        const QString wanted = identity(message);
        QList<ChatMessage> found;
        auto line = std::lower_bound(m_lines.begin(), m_lines.end(), second,
                                     [](const Line& line, int second) { return line.second < second; });
        for (; line != m_lines.end() && line->second == second; ++line) {
            const auto bytes = QByteArray::fromRawData(m_data.constData() + line->start, line->size);
            const auto entry = parseLogLine(bytes, m_logFile, line->start, {});
            if (entry && identity(entry->message) == wanted) found.append(entry->message);
        }
        return found;
    }

private:
    struct Line {
        int second;  // Of the day
        qsizetype start;
        qsizetype size;
    };

    static int secondOf(const char* time)  // "HH:mm:ss"
    {
        const auto number = [time](int at) { return (time[at] - '0') * 10 + time[at + 1] - '0'; };
        return (number(0) * 60 + number(3)) * 60 + number(6);
    }

    const LogFile m_logFile;
    QByteArray m_data;
    std::vector<Line> m_lines;  // Sorted by time, then as in the file
};

} // namespace

void addTranslations(QList<LogEntry>& entries, const QList<LogFile>& files)
{
    std::map<QString, TranslationFile> opened;
    QHash<QString, int> used;  // To tell several messages of a user in the same second apart
    for (LogEntry& entry : entries) {
        const QDate date = entry.message.timestamp().toLocalTime().date();
        const auto kind = entry.message.messageType() == MessageType::Speech ? LogFile::Kind::Speech : LogFile::Kind::Chat;
        for (const LogFile& file : files) {
            if (file.language.isEmpty() || file.kind != kind || file.date != date || !(file.channel == entry.channel)) continue;
            const auto translations = opened.try_emplace(file.path, file).first->second.of(entry.message);
            if (translations.isEmpty()) continue;
            const int index = used[file.path + identity(entry.message)]++;
            if (index < translations.size() && entry.message.translation().isEmpty())
                setTranslation(entry.message, translations[index].rawContent());
        }
    }
}

QList<LogEntry> originalsOf(const QList<LogEntry>& translations, const LogFile& file,
                            const QList<LogFile>& originals, const KickBadges& kickBadges)
{
    if (translations.isEmpty()) return {};
    const TranslationFile translationFile(file);
    std::vector<std::unique_ptr<LogWindow>> windows;
    for (const LogFile& original : originals) windows.push_back(std::make_unique<LogWindow>(original, kickBadges));

    QList<LogEntry> entries;
    for (LogEntry entry : translations) {
        const QString translation = entry.message.rawContent();
        const QString wanted = identity(entry.message);
        QList<LogEntry> candidates;
        for (auto window = windows.begin(); window != windows.end() && candidates.isEmpty(); ++window) {
            candidates = (*window)->at(entry.message.timestamp().toSecsSinceEpoch());
            candidates.removeIf([&](const LogEntry& candidate) { return identity(candidate.message) != wanted; });
        }

        if (candidates.isEmpty()) {
            entry.message.setRawContent({});
        } else {
            const auto same = translationFile.of(entry.message);
            const auto index = std::find_if(same.begin(), same.end(), [&](const ChatMessage& message) {
                return message.id() == entry.message.id();
            }) - same.begin();
            entry = candidates[qMin<qsizetype>(index, candidates.size() - 1)];
        }
        setTranslation(entry.message, translation);
        entries.append(entry);
    }
    return entries;
}

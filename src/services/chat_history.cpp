#include "chat_history.h"
#include "chat_logger.h"
#include "log_file.h"
#include "settings_manager.h"
#include "providers/chat_provider.h"
#include <QDir>
#include <QFile>
#include <QSet>
#include <functional>

namespace {

// Enough for a few hundred messages; the files of a busy day are far bigger
constexpr qint64 MAX_BYTES_PER_FILE = 256 * 1024;

struct LogLine {
    LogFile file;
    qint64 offset;
    QString text;
};

using Parser = std::function<QList<ChatMessage>(const QList<LogLine>&)>;

// The last whole lines of the file. wasCut tells that there are older ones.
QList<LogLine> lastLines(const LogFile& logFile, bool& wasCut)
{
    wasCut = false;
    QFile file(logFile.path);
    if (!file.open(QIODevice::ReadOnly)) return {};

    const qint64 start = qMax<qint64>(0, file.size() - MAX_BYTES_PER_FILE);
    wasCut = start > 0;
    file.seek(start);
    if (wasCut) file.readLine();

    QList<LogLine> lines;
    while (!file.atEnd()) {
        const qint64 offset = file.pos();
        const QByteArray line = file.readLine();
        if (line.endsWith('\n')) lines.append({logFile, offset, QString::fromUtf8(line.chopped(1))});
    }
    return lines;
}

QList<ChatMessage> lastMessages(const QString& directory, const NamedChannel& channel, const Parser& parse, int limit)
{
    if (directory.isEmpty()) return {};

    QList<LogLine> lines;
    QList<ChatMessage> messages;
    QDate newestDay;
    const QStringList files = QDir(directory).entryList({"*-[0-9][0-9]-[0-9][0-9].txt", "*-[0-9][0-9]-[0-9][0-9].jsonl"},
                                                       QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString& name : files) {
        const QDate date = QDate::fromString(name.left(10), "yyyy-MM-dd");
        if (!date.isValid()) continue;
        // Go past midnight, but not back to a visit long before
        if (newestDay.isValid() && date < newestDay.addDays(-1)) break;

        bool wasCut = false;
        lines = lastLines({directory + "/" + name, channel, date}, wasCut) + lines;
        messages = parse(lines);
        if (!messages.isEmpty() && !newestDay.isValid()) newestDay = date;
        if (wasCut || messages.size() >= limit) break;
    }
    return messages;
}

QList<ChatMessage> parseChatLog(const QList<LogLine>& lines, const QString& channelId)
{
    QList<ChatMessage> messages;
    for (const LogLine& line : lines)
        if (const auto message = parsePlainLine(line.text, line.file, line.offset, channelId)) messages.append(*message);
    return messages;
}

QList<ChatMessage> withoutRepeats(const QList<ChatMessage>& messages)
{
    QSet<QString> seen;
    QList<ChatMessage> result;
    for (const ChatMessage& message : messages) {
        if (seen.contains(message.id())) continue;
        seen.insert(message.id());
        result.append(message);
    }
    return result;
}

} // namespace

QList<ChatMessage> ChatHistory::load(ChatProvider* provider, const QString& channelName)
{
    const SettingsManager* settings = SettingsManager::instance();
    const int limit = qBound(1, settings->messageHistoryLimit(), MAX_MESSAGES);
    const NamedChannel channel{provider->platform(), channelName.toLower()};
    QList<ChatMessage> messages;

    if (settings->enableRawLogging() && !settings->rawLogPath().isEmpty()) {
        const auto parseRaw = [provider](const QList<LogLine>& lines) {
            QStringList texts;
            for (const LogLine& line : lines) texts.append(line.text);
            return provider->parseRawLog(texts);
        };
        messages = lastMessages(ChatLogger::channelDirectory(settings->rawLogPath(),
                                                             provider->platform(), channelName),
                                channel, parseRaw, limit);
    }
    if (messages.isEmpty() && settings->enableChatLogging() && !settings->chatLogPath().isEmpty()) {
        const auto parseChat = [provider](const QList<LogLine>& lines) {
            return parseChatLog(lines, provider->currentChannelId());
        };
        messages = lastMessages(ChatLogger::channelDirectory(settings->chatLogPath(),
                                                             provider->platform(), channelName),
                                channel, parseChat, limit);
    }

    // The log can hold a message twice if the chat was open under two accounts
    messages = withoutRepeats(messages);
    if (messages.size() > limit) messages = messages.mid(messages.size() - limit);
    for (ChatMessage& message : messages) message.setRestored(ChatMessage::Restored::Yes);
    if (!messages.isEmpty()) messages.last().setRestored(ChatMessage::Restored::Last);
    return messages;
}

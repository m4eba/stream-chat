#include "log_file.h"
#include "core/color_utils.h"
#include "providers/twitch/twitch_message.h"
#include "settings_manager.h"
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <tuple>

namespace {

QString folderName(PlatformType platform) { return platform == PlatformType::Kick ? "kick" : "twitch"; }

// What the plain log contains of a message, to recognize it in both logs
QString plainIdentity(const LogEntry& entry)
{
    QString content = entry.message.rawContent();
    content.replace('\n', ' ').replace('\r', ' ');
    return QString::number(static_cast<int>(entry.channel.platform)) + entry.channel.name + ' ' +
           entry.message.timestamp().toLocalTime().toString("HH:mm:ss") + ' ' +
           entry.message.user().shownName() + ' ' + content;
}

// "[19:42:07.320] text", see ChatLogger::logCaptionTranslation()
std::optional<ChatMessage> parseSpeechLine(const QString& line, const LogFile& file, qint64 offset)
{
    const auto timeEnd = line.indexOf("] ");
    const QTime time = QTime::fromString(line.mid(1, timeEnd - 1), Qt::ISODateWithMs);
    if (timeEnd < 0 || !time.isValid()) return std::nullopt;
    ChatMessage message(QString("%1:%2").arg(file.path).arg(offset), {}, {}, line.mid(timeEnd + 2),
                        file.channel.platform);
    message.setTimestamp(QDateTime(file.date, time));
    message.setMessageType(MessageType::Speech);
    return message;
}

// "2026-03-01", "2026-03-01-german", "2026-03-01-stream" or "2026-03-01-stream-german"
bool readFileName(const QString& name, LogFile& file)
{
    file.date = QDate::fromString(name.left(10), "yyyy-MM-dd");
    QString rest = name.mid(10);
    if (rest == "-stream" || rest.startsWith("-stream-")) {
        file.kind = LogFile::Kind::Speech;
        rest.remove(0, 7);
    }
    file.language = rest.mid(1);
    return file.date.isValid() && (rest.isEmpty() || (rest.startsWith('-') && !file.language.isEmpty()));
}

} // namespace

LogPaths LogPaths::fromSettings()
{
    const auto* settings = SettingsManager::instance();
    return {settings->chatLogPath(), settings->rawLogPath(), settings->transcriptLogPath()};
}

// "[19:42:07] Name: text" or "[19:42:07] * Name text", see ChatLogger::formatMessageLine()
std::optional<ChatMessage> parsePlainLine(const QString& line, const LogFile& file, qint64 offset,
                                          const QString& channelId)
{
    const QTime time = QTime::fromString(line.mid(1, 8), "HH:mm:ss");
    if (!time.isValid() || line.mid(9, 2) != "] ") return std::nullopt;
    const QString rest = line.mid(11);
    if (rest.startsWith("*** ")) return std::nullopt;  // Event, not a message

    const bool isAction = rest.startsWith("* ");
    const QString separator = isAction ? " " : ": ";
    const int nameStart = isAction ? 2 : 0;
    const int nameEnd = rest.indexOf(separator, nameStart);
    if (nameEnd <= nameStart) return std::nullopt;

    const QString name = rest.mid(nameStart, nameEnd - nameStart);
    ChatUser user(QString(), name.toLower(), name, file.channel.platform);
    user.setColor(ColorUtils::defaultTwitchColor(name));
    // The position makes the ID stable, so the view can keep its place when it reloads
    ChatMessage message(QString("%1:%2").arg(file.path).arg(offset), channelId, user,
                        rest.mid(nameEnd + separator.size()), file.channel.platform);
    message.setTimestamp(QDateTime(file.date, time));
    if (isAction) message.setMessageType(MessageType::Action);
    return message;
}

std::optional<LogEntry> parseLogLine(const QByteArray& line, const LogFile& file, qint64 offset,
                                     const KickBadges& kickBadges)
{
    // Both logs can be in the same folder, so go by the line and not by the file
    std::optional<ChatMessage> message;
    const bool isPlain = line.startsWith('[');
    if (file.kind == LogFile::Kind::Speech) {
        message = parseSpeechLine(QString::fromUtf8(line), file, offset);
    } else if (isPlain) {
        message = parsePlainLine(QString::fromUtf8(line), file, offset);
    } else if (line.startsWith('{')) {
        const auto frame = QJsonDocument::fromJson(line).object();
        if (frame["event"].toString() != "App\\Events\\ChatMessageEvent") return std::nullopt;
        message = KickMessage::parse(KickMessage::frameData(frame), QString(), kickBadges.value(file.channel.name));
    } else {
        const auto irc = TwitchMessage::parseLine(QString::fromUtf8(line));
        if (irc && irc->command == "PRIVMSG")
            message = TwitchMessage::parseChatMessage(*irc, irc->tags.value("room-id"), file.channel.name);
    }
    if (!message) return std::nullopt;
    return LogEntry{*message, file.channel, !isPlain};
}

// The plain log doesn't have the ID of a message, so go by what it does have
bool isSameEntry(const LogEntry& a, const LogEntry& b)
{
    if (a.message.id() == b.message.id()) return true;
    if (a.fromRawLog == b.fromRawLog || !(a.channel == b.channel)) return false;
    const auto oneLine = [](QString text) { return text.replace('\n', ' ').replace('\r', ' '); };
    return a.message.timestamp().toSecsSinceEpoch() == b.message.timestamp().toSecsSinceEpoch() &&
           a.message.user().shownName() == b.message.user().shownName() &&
           oneLine(a.message.rawContent()) == oneLine(b.message.rawContent());
}

QList<LogEntry> mergeLogs(const QList<LogEntry>& found)
{
    QSet<QString> inRawLog;
    QHash<QString, qsizetype> positions;
    for (const auto& entry : found)
        if (entry.fromRawLog) inRawLog.insert(plainIdentity(entry));
    QList<LogEntry> merged;
    for (const auto& entry : found) {
        if (!entry.fromRawLog && inRawLog.contains(plainIdentity(entry))) continue;
        const QString id = entry.message.id();
        if (const auto known = positions.constFind(id); !id.isEmpty() && known != positions.constEnd()) {
            // Found by its text and by its translation
            if (merged[*known].message.translation().isEmpty())
                merged[*known].message.setTranslation(entry.message.translation());
            continue;
        }
        positions.insert(id, merged.size());
        merged.append(entry);
    }
    std::stable_sort(merged.begin(), merged.end(), [](const LogEntry& a, const LogEntry& b) {
        return a.message.timestamp() < b.message.timestamp();
    });
    return merged;
}

QList<LogFile> logFiles(const NamedChannel& channel, const LogPaths& paths)
{
    QList<LogFile> files;
    QSet<QString> seen;
    for (const QString& root : {paths.raw, paths.chat, paths.transcripts}) {
        if (root.isEmpty()) continue;
        const QDir dir(root + "/" + folderName(channel.platform) + "/" + channel.name);
        for (const auto& info : dir.entryInfoList({"*.txt", "*.jsonl"}, QDir::Files)) {
            LogFile file{info.canonicalFilePath(), channel, {}};
            if (!readFileName(info.completeBaseName(), file) || seen.contains(file.path)) continue;
            seen.insert(file.path);
            files.append(file);
        }
    }
    return files;
}

QList<NamedChannel> loggedChannels(const LogPaths& paths)
{
    QList<NamedChannel> channels;
    for (const QString& root : {paths.chat, paths.raw, paths.transcripts}) {
        if (root.isEmpty()) continue;
        for (const auto platform : {PlatformType::Twitch, PlatformType::Kick}) {
            const auto names = QDir(root + "/" + folderName(platform)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString& name : names) {
                const NamedChannel channel{platform, name};
                if (!channels.contains(channel)) channels.append(channel);
            }
        }
    }
    std::sort(channels.begin(), channels.end(), [](const NamedChannel& a, const NamedChannel& b) {
        return std::tie(a.name, a.platform) < std::tie(b.name, b.platform);
    });
    return channels;
}

QString channelModifierValue(const NamedChannel& channel, const QList<NamedChannel>& all)
{
    const bool isAmbiguous = std::any_of(all.begin(), all.end(), [&](const NamedChannel& other) {
        return other.name == channel.name && other.platform != channel.platform;
    });
    return isAmbiguous ? folderName(channel.platform) + "/" + channel.name : channel.name;
}

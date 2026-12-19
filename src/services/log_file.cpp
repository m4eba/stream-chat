#include "log_file.h"
#include "core/color_utils.h"
#include "providers/twitch/twitch_message.h"
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <tuple>

namespace {

QString folderName(PlatformType platform) { return platform == PlatformType::Kick ? "kick" : "twitch"; }

// "[19:42:07] Name: text" or "[19:42:07] * Name text", see ChatLogger::formatMessageLine()
std::optional<ChatMessage> parsePlainLine(const QString& line, const LogFile& file, qint64 offset)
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
    ChatMessage message(QString("%1:%2").arg(file.path).arg(offset), QString(), user,
                        rest.mid(nameEnd + separator.size()), file.channel.platform);
    message.setTimestamp(QDateTime(file.date, time));
    if (isAction) message.setMessageType(MessageType::Action);
    return message;
}

// What the plain log contains of a message, to recognize it in both logs
QString plainIdentity(const LogEntry& entry)
{
    QString content = entry.message.rawContent();
    content.replace('\n', ' ').replace('\r', ' ');
    const auto user = entry.message.user();
    return QString::number(static_cast<int>(entry.channel.platform)) + entry.channel.name + ' ' +
           entry.message.timestamp().toLocalTime().toString("HH:mm:ss") + ' ' +
           (user.displayName().isEmpty() ? user.username() : user.displayName()) + ' ' + content;
}

} // namespace

std::optional<LogEntry> parseLogLine(const QByteArray& line, const LogFile& file, qint64 offset,
                                     const KickBadges& kickBadges)
{
    // Both logs can be in the same folder, so go by the line and not by the file
    std::optional<ChatMessage> message;
    const bool isPlain = line.startsWith('[');
    if (isPlain) {
        message = parsePlainLine(QString::fromUtf8(line), file, offset);
    } else if (line.startsWith('{')) {
        const auto frame = QJsonDocument::fromJson(line).object();
        if (frame["event"].toString() != "App\\Events\\ChatMessageEvent") return std::nullopt;
        const auto data = frame["data"];
        message = KickMessage::parse(
            data.isObject() ? data.toObject() : QJsonDocument::fromJson(data.toString().toUtf8()).object(),
            QString(), kickBadges.value(file.channel.name));
    } else {
        const auto irc = TwitchMessage::parseLine(QString::fromUtf8(line));
        if (irc && irc->command == "PRIVMSG")
            message = TwitchMessage::parseChatMessage(*irc, irc->tags.value("room-id"), file.channel.name);
    }
    if (!message) return std::nullopt;
    return LogEntry{*message, file.channel, !isPlain};
}

QList<LogEntry> mergeLogs(const QList<LogEntry>& found)
{
    QSet<QString> inRawLog;
    for (const auto& entry : found)
        if (entry.fromRawLog) inRawLog.insert(plainIdentity(entry));
    QList<LogEntry> merged;
    for (const auto& entry : found)
        if (entry.fromRawLog || !inRawLog.contains(plainIdentity(entry))) merged.append(entry);
    std::stable_sort(merged.begin(), merged.end(), [](const LogEntry& a, const LogEntry& b) {
        return a.message.timestamp() < b.message.timestamp();
    });
    return merged;
}

QList<LogFile> logFiles(const NamedChannel& channel, const QString& chatLogPath, const QString& rawLogPath)
{
    QList<LogFile> files;
    QSet<QString> seen;
    for (const QString& root : {rawLogPath, chatLogPath}) {
        if (root.isEmpty()) continue;
        const QDir dir(root + "/" + folderName(channel.platform) + "/" + channel.name);
        for (const auto& info : dir.entryInfoList({"*.txt", "*.jsonl"}, QDir::Files)) {
            const QDate date = QDate::fromString(info.completeBaseName(), "yyyy-MM-dd");
            const QString path = info.canonicalFilePath();
            if (!date.isValid() || seen.contains(path)) continue;
            seen.insert(path);
            files.append({path, channel, date});
        }
    }
    return files;
}

QList<NamedChannel> loggedChannels(const QString& chatLogPath, const QString& rawLogPath)
{
    QList<NamedChannel> channels;
    for (const QString& root : {chatLogPath, rawLogPath}) {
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

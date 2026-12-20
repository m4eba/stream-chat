#include "log_replay.h"
#include <QFile>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>
#include "providers/kick/kick_chat_provider.h"
#include "providers/twitch/twitch_chat_provider.h"
#include "services/badge_cache.h"
#include "services/chat_logger.h"
#include "services/log_file.h"
#include "services/settings_manager.h"

namespace {

constexpr qint64 NONE = -1;

// When the line was logged, or NONE
qint64 timeOf(const QByteArray& line, const QDate& date, bool isRaw)
{
    if (!isRaw) {
        const QTime time = line.startsWith('[') ? QTime::fromString(QString::fromLatin1(line.mid(1, 8)), "HH:mm:ss") : QTime();
        return time.isValid() ? QDateTime(date, time).toMSecsSinceEpoch() : NONE;
    }
    static const QRegularExpression pattern(R"(tmi-sent-ts=(\d+)|created_at\\*"\s*:\s*\\*"([^"\\]+))");
    const auto match = pattern.match(QString::fromUtf8(line));
    if (match.hasCaptured(1)) return match.captured(1).toLongLong();
    const QDateTime time = QDateTime::fromString(match.captured(2), Qt::ISODate);
    return time.isValid() ? time.toMSecsSinceEpoch() : NONE;
}

// Begin of the first line from that time on
qint64 findTime(QFile& file, qint64 time, const QDate& date, bool isRaw)
{
    qint64 low = 0;
    qint64 high = file.size();
    while (low < high) {
        const qint64 middle = low + (high - low) / 2;
        file.seek(middle);
        if (middle > 0) file.readLine();  // The rest of a line
        qint64 begin = file.pos();
        qint64 found = NONE;
        while (begin < high && found == NONE) {
            found = timeOf(file.readLine(), date, isRaw);
            if (found == NONE) begin = file.pos();
        }
        if (found == NONE || found >= time) high = middle;
        else low = file.pos();
    }
    // Between two lines every place leads to the same one
    file.seek(low);
    while (!file.atEnd()) {
        const qint64 begin = file.pos();
        if (timeOf(file.readLine(), date, isRaw) >= time) return begin;
    }
    return file.size();
}

}  // namespace

LogReplay::LogReplay(const Vod& vod, const QString& channelName)
    : m_end(vod.isRunning ? QDateTime::currentDateTime() : vod.start.addMSecs(qint64(1000 * vod.duration)))
{
    const auto* settings = SettingsManager::instance();
    m_rawFolder = ChatLogger::channelDirectory(settings->rawLogPath(), vod.platform, channelName);
    m_plainFolder = ChatLogger::channelDirectory(settings->chatLogPath(), vod.platform, channelName);
    if (vod.platform == PlatformType::Kick) {
        m_parser = std::make_unique<KickChatProvider>();
    } else {
        m_parser = std::make_unique<TwitchChatProvider>();
        BadgeCache::instance()->loadGlobalBadges();
        BadgeCache::instance()->loadChannelBadges(channelName);
    }
    m_parser->setChannel(vod.channelId, channelName);
}

LogReplay::~LogReplay() = default;

LogReplay::Log LogReplay::logOf(const QDate& date) const
{
    const QString day = date.toString("yyyy-MM-dd");
    for (const QString& path : {m_rawFolder + '/' + day + ".jsonl", m_rawFolder + '/' + day + ".txt"})
        if (QFile::exists(path)) return {path, date, true};
    const QString plain = m_plainFolder + '/' + day + ".txt";
    return {QFile::exists(plain) ? plain : QString(), date, false};
}

void LogReplay::load(qint64 from, bool withEarlier, const Handler& handler)
{
    QTimer::singleShot(0, this, [=] { handler(read(from, withEarlier)); });
}

ReplayPage LogReplay::read(qint64 from, bool withEarlier) const
{
    ReplayPage page;
    const QDate lastDay = qMax(m_end.toLocalTime().date(), QDateTime::fromMSecsSinceEpoch(from).date());
    bool hasLog = false;
    for (QDate date = QDateTime::fromMSecsSinceEpoch(from).date(); date <= lastDay; date = date.addDays(1)) {
        const Log log = logOf(date);
        QFile file(log.path);
        if (log.path.isEmpty() || !file.open(QIODevice::ReadOnly)) continue;
        hasLog = true;

        const qint64 begin = findTime(file, from, date, log.isRaw);
        if (withEarlier) page.messages += readPart(file, log, qMax<qint64>(0, begin - EARLIER_PART), begin);
        withEarlier = false;
        const QList<ChatMessage> messages = readPart(file, log, begin, qMin(file.size(), begin + PART));
        if (messages.isEmpty()) continue;

        page.messages += messages;
        const bool isWhole = begin + PART >= file.size();
        const qint64 last = messages.last().timestamp().toMSecsSinceEpoch();
        if (!isWhole) page.next = qMax(from + 1000, last);
        else if (date == QDate::currentDate()) page.next = qMax(from, last);  // More may still be logged
        else page.next = QDateTime(date.addDays(1), QTime(0, 0)).toMSecsSinceEpoch();
        page.isEnd = isWhole && date >= lastDay;
        return page;
    }
    page.next = from;
    page.isEnd = true;
    if (!hasLog) page.error = "There is no local log from the time of this VOD";
    return page;
}

// The whole lines that begin there
QList<ChatMessage> LogReplay::readPart(QFile& file, const Log& log, qint64 start, qint64 end) const
{
    file.seek(start);
    if (start > 0) {
        file.seek(start - 1);
        file.readLine();  // Nothing but the line break if a line begins at the start
    }
    QStringList rawLines;
    const LogFile plainFile{log.path, {m_parser->platform(), m_parser->currentChannelName()}, log.date};
    QList<ChatMessage> plainMessages;
    while (file.pos() < end) {
        const qint64 position = file.pos();
        const QByteArray line = file.readLine();
        const QString text = QString::fromUtf8(line).trimmed();
        if (!log.isRaw) {
            if (const auto message = parsePlainLine(text, plainFile, position, m_parser->currentChannelId()))
                plainMessages.append(*message);
        } else if (!line.contains(" CLEARCHAT ")) {
            // A cleared chat would also take the messages that are to be shown until then
            rawLines.append(text);
        }
    }
    return log.isRaw ? m_parser->parseRawLog(rawLines) : plainMessages;
}

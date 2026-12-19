#include "chat_logger.h"
#include "settings_manager.h"
#include "core/logging.h"
#include <QDir>
#include <QTextStream>
#include <QDateTime>
#include <functional>
#include <QRegularExpression>

namespace {

// Lines only have a time, so the file has to be the one of their day, also if they are written after midnight
QDate dayOf(const QDateTime& time)
{
    return time.isValid() ? time.toLocalTime().date() : QDate::currentDate();
}

}  // namespace

ChatLogger* ChatLogger::s_instance = nullptr;

ChatLogger* ChatLogger::instance()
{
    if (!s_instance) {
        s_instance = new ChatLogger();
    }
    return s_instance;
}

ChatLogger::ChatLogger(QObject* parent)
    : QObject(parent)
{
    // Close stale files (day rollover) every 60 seconds
    m_flushTimer = new QTimer(this);
    connect(m_flushTimer, &QTimer::timeout, this, &ChatLogger::closeStaleFiles);
    m_flushTimer->start(60000);
}

// --- Normal logging ---

void ChatLogger::logMessage(PlatformType platform, const QString& channelName,
                            const ChatMessage& message)
{
    if (!SettingsManager::instance()->enableChatLogging()) return;

    QString logPath = SettingsManager::instance()->chatLogPath();
    if (logPath.isEmpty()) return;

    ChannelLogKey key{platform, channelName.toLower()};
    if (isDuplicateMessage(key, message.id())) return;

    QString line = formatMessageLine(message, message.rawContent());
    line.replace('\n', ' ').replace('\r', ' ');
    if (line.isEmpty()) return;

    QFile* file = getLogFile(logPath, platform, channelName, dayOf(message.timestamp()));
    if (!file) return;

    file->write(line.toUtf8());
    file->write("\n");
    file->flush();
}

void ChatLogger::logEvent(PlatformType platform, const QString& channelName,
                          ChatEventPtr event)
{
    if (!SettingsManager::instance()->enableChatLogging()) return;

    QString logPath = SettingsManager::instance()->chatLogPath();
    if (logPath.isEmpty()) return;

    if (!event) return;
    QString line = formatEventLine(event);
    line.replace('\n', ' ').replace('\r', ' ');
    if (line.isEmpty()) return;

    // Deduplicate events by type + user + timestamp second
    QString eventKey = QString::number(static_cast<int>(event->type())) + ":";
    if (auto* ban = dynamic_cast<BanEvent*>(event.data())) {
        eventKey += ban->userId();
    } else if (auto* timeout = dynamic_cast<TimeoutEvent*>(event.data())) {
        eventKey += timeout->userId();
    } else if (auto* sub = dynamic_cast<SubscriptionEvent*>(event.data())) {
        eventKey += sub->userId();
    } else if (auto* raid = dynamic_cast<RaidEvent*>(event.data())) {
        eventKey += raid->raiderUserId();
    }
    eventKey += ":" + QString::number(event->timestamp().toSecsSinceEpoch());

    ChannelLogKey key{platform, channelName.toLower()};
    if (isDuplicateMessage(key, eventKey)) return;

    QFile* file = getLogFile(logPath, platform, channelName, dayOf(event->timestamp()));
    if (!file) return;

    file->write(line.toUtf8());
    file->write("\n");
    file->flush();
}

// --- Raw logging ---

void ChatLogger::logRaw(PlatformType platform, const QString& channelName,
                        const QString& rawData)
{
    if (!SettingsManager::instance()->enableRawLogging()) return;

    QString rawLogPath = SettingsManager::instance()->rawLogPath();
    if (rawLogPath.isEmpty()) return;

    // Filter out PING/PONG
    if (rawData.startsWith("PING") || rawData.startsWith("PONG")) return;

    // Kick pusher ping/pong
    if (rawData.contains("\"pusher:ping\"") || rawData.contains("\"pusher:pong\"")) return;

    ChannelLogKey key{platform, channelName.toLower()};
    if (isDuplicateRaw(key, rawData)) return;

    QFile* file = getLogFile(rawLogPath, platform, channelName, QDate::currentDate(),
                             platform == PlatformType::Kick ? ".jsonl" : ".txt");
    if (!file) return;

    // Ensure single line (compact JSON for Kick, IRC already single-line for Twitch)
    QString line = rawData;
    line.replace('\n', ' ');
    line.replace('\r', ' ');

    file->write(line.toUtf8());
    file->write("\n");
    file->flush();
}

// --- Captions and translations ---

void ChatLogger::logCaption(PlatformType platform, const QString& channelName, const QDateTime& time,
                            const QString& text)
{
    logCaptionTranslation(platform, channelName, time, {}, text);
}

void ChatLogger::logCaptionTranslation(PlatformType platform, const QString& channelName, const QDateTime& time,
                                       const QString& language, const QString& translation)
{
    const auto* settings = SettingsManager::instance();
    if (!settings->enableTranscriptLogging()) return;
    writeLine(getLogFile(settings->transcriptLogPath(), platform, channelName, dayOf(time),
                         "-stream" + languageSuffix(language)),
              QString("[%1] %2").arg(time.toString("HH:mm:ss.zzz"), translation));
}

void ChatLogger::logChatTranslation(PlatformType platform, const QString& channelName, const ChatMessage& message,
                                    const QString& language, const QString& translation)
{
    const auto* settings = SettingsManager::instance();
    if (!settings->enableChatLogging()) return;
    writeLine(getLogFile(settings->chatLogPath(), platform, channelName, dayOf(message.timestamp()),
                         languageSuffix(language)),
              formatMessageLine(message, translation));
}

QString ChatLogger::languageSuffix(const QString& language)
{
    if (language.isEmpty()) return ".txt";
    // Users can type any name
    static const QRegularExpression notInFileNames("[^\\p{L}\\p{N}]+");
    return "-" + language.toLower().replace(notInFileNames, "-") + ".txt";
}

void ChatLogger::writeLine(QFile* file, QString line)
{
    if (!file) return;
    line.replace('\n', ' ').replace('\r', ' ');
    file->write(line.toUtf8() + '\n');
    file->flush();
}

// --- File management ---

QString ChatLogger::channelDirectory(const QString& basePath, PlatformType platform,
                                     const QString& channelName)
{
    static const QRegularExpression validChannel("^[A-Za-z0-9_-]+$");
    if (!validChannel.match(channelName).hasMatch()) return {};
    return basePath + "/" + platformString(platform) + "/" + channelName.toLower();
}

QFile* ChatLogger::getLogFile(const QString& basePath, PlatformType platform,
                              const QString& channelName, const QDate& date,
                              const QString& suffix)
{
    const QString dirPath = channelDirectory(basePath, platform, channelName);
    if (dirPath.isEmpty()) return nullptr;
    QString filePath = dirPath + "/" + date.toString("yyyy-MM-dd") + suffix;

    // Return cached handle if already open
    if (m_openFiles.contains(filePath)) {
        return m_openFiles[filePath];
    }

    // Create directory structure
    QDir dir;
    if (!dir.mkpath(dirPath)) {
        qCWarning(lcChat) << "[ChatLogger] Failed to create directory:" << dirPath;
        return nullptr;
    }

    // Open file in append mode
    QFile* file = new QFile(filePath);
    if (!file->open(QIODevice::Append | QIODevice::Text)) {
        qCWarning(lcChat) << "[ChatLogger] Failed to open log file:" << filePath;
        delete file;
        return nullptr;
    }

    m_openFiles[filePath] = file;
    return file;
}

void ChatLogger::flushAll()
{
    for (QFile* file : m_openFiles) {
        if (file->isOpen()) {
            file->flush();
        }
    }
}

void ChatLogger::closeStaleFiles()
{
    // Close files whose date no longer matches today (day rolled over)
    QString today = QDate::currentDate().toString("yyyy-MM-dd");
    QStringList toRemove;

    for (auto it = m_openFiles.begin(); it != m_openFiles.end(); ++it) {
        if (!it.key().contains(today)) {
            it.value()->flush();
            it.value()->close();
            delete it.value();
            toRemove.append(it.key());
        }
    }

    for (const QString& key : toRemove) {
        m_openFiles.remove(key);
    }
}

// --- Deduplication ---

bool ChatLogger::isDuplicateMessage(const ChannelLogKey& key, const QString& messageId)
{
    ChannelLogState& state = m_channelState[key];

    if (state.recentMessageIds.contains(messageId)) {
        return true;
    }

    state.recentMessageIds.insert(messageId);
    state.messageIdOrder.append(messageId);

    while (state.messageIdOrder.size() > MAX_DEDUP_ENTRIES) {
        QString oldest = state.messageIdOrder.takeFirst();
        state.recentMessageIds.remove(oldest);
    }

    return false;
}

bool ChatLogger::isDuplicateRaw(const ChannelLogKey& key, const QString& rawData)
{
    ChannelLogState& state = m_channelState[key];

    size_t hash = qHash(rawData);
    if (state.recentRawHashes.contains(hash)) {
        return true;
    }

    state.recentRawHashes.insert(hash);
    state.rawHashOrder.append(hash);

    while (state.rawHashOrder.size() > MAX_DEDUP_ENTRIES) {
        size_t oldest = state.rawHashOrder.takeFirst();
        state.recentRawHashes.remove(oldest);
    }

    return false;
}

// --- Formatting ---

QString ChatLogger::platformString(PlatformType platform)
{
    switch (platform) {
    case PlatformType::Twitch: return "twitch";
    case PlatformType::Kick: return "kick";
    default: return "unknown";
    }
}

QString ChatLogger::formatMessageLine(const ChatMessage& message, const QString& text)
{
    QString time = message.timestamp().isValid()
        ? message.timestamp().toLocalTime().toString("HH:mm:ss")
        : QDateTime::currentDateTime().toString("HH:mm:ss");

    QString username = message.user().displayName();
    if (username.isEmpty()) {
        username = message.user().username();
    }

    switch (message.messageType()) {
    case MessageType::Chat:
        return QString("[%1] %2: %3").arg(time, username, text);

    case MessageType::Action:
        return QString("[%1] * %2 %3").arg(time, username, text);

    case MessageType::Subscription:
    case MessageType::Raid:
        return QString("[%1] *** %2").arg(time, text);

    case MessageType::System:
    case MessageType::Announcement:
        return QString("[%1] *** %2").arg(time, text);

    default:
        return QString("[%1] %2: %3").arg(time, username, text);
    }
}

QString ChatLogger::formatEventLine(ChatEventPtr event)
{
    QString time = event->timestamp().isValid()
        ? event->timestamp().toLocalTime().toString("HH:mm:ss")
        : QDateTime::currentDateTime().toString("HH:mm:ss");

    switch (event->type()) {
    case ChatEventType::Ban: {
        auto* ban = dynamic_cast<BanEvent*>(event.data());
        if (ban) {
            return QString("[%1] *** %2 was banned").arg(time, ban->username());
        }
        break;
    }
    case ChatEventType::Timeout: {
        auto* timeout = dynamic_cast<TimeoutEvent*>(event.data());
        if (timeout) {
            return QString("[%1] *** %2 timed out for %3s")
                .arg(time, timeout->username(), QString::number(timeout->durationSeconds()));
        }
        break;
    }
    case ChatEventType::Subscription:
    case ChatEventType::Resubscription: {
        auto* sub = dynamic_cast<SubscriptionEvent*>(event.data());
        if (sub) {
            QString msg = QString("[%1] *** %2 subscribed").arg(time, sub->username());
            if (sub->months() > 1) {
                msg += QString(" for %1 months").arg(sub->months());
            }
            if (sub->tier() > 0) {
                msg += QString(" (Tier %1)").arg(sub->tier());
            }
            if (!sub->message().isEmpty()) {
                msg += ": " + sub->message();
            }
            return msg;
        }
        break;
    }
    case ChatEventType::GiftSubscription: {
        auto* sub = dynamic_cast<SubscriptionEvent*>(event.data());
        if (sub) {
            return QString("[%1] *** %2 gifted a subscription").arg(time, sub->username());
        }
        break;
    }
    case ChatEventType::Raid: {
        auto* raid = dynamic_cast<RaidEvent*>(event.data());
        if (raid) {
            return QString("[%1] *** %2 raided with %3 viewers")
                .arg(time, raid->raiderUsername(), QString::number(raid->viewerCount()));
        }
        break;
    }
    default:
        break;
    }

    return QString();
}

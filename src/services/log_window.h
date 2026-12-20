#ifndef LOG_WINDOW_H
#define LOG_WINDOW_H

#include <QFile>
#include "log_file.h"

// Reads the messages around a time from a log file, without reading all of it
class LogWindow {
public:
    LogWindow(const LogFile& logFile, const KickBadges& kickBadges);

    // At least count messages on each side of the anchor, if there are as many
    QList<LogEntry> around(const LogEntry& anchor, int count) const;
    // All messages of a second
    QList<LogEntry> at(qint64 second) const;

private:
    qint64 lineEnd(qint64 start) const;  // Behind the newline
    std::optional<LogEntry> parse(qint64 start, qint64 end) const;
    qint64 findTime(qint64 second, qint64 step) const;

    const LogFile m_logFile;
    const KickBadges& m_kickBadges;
    QFile m_file;
    const char* m_data = nullptr;
    qint64 m_size = 0;
};

#endif // LOG_WINDOW_H

#ifndef LOG_CONTEXT_H
#define LOG_CONTEXT_H

#include "log_file.h"

// Messages around another one in the same channel, oldest first
struct LogContext {
    QList<LogEntry> before;
    QList<LogEntry> after;
};

// Reads up to count messages on each side of the anchor from the saved logs. Only looks at the
// part of the files around its time, so this is fast enough for the UI thread.
LogContext findLogContext(const LogEntry& anchor, int count, const QString& chatLogPath,
                          const QString& rawLogPath, const KickBadges& kickBadges);

// Adds the context of the entry at index to a list that is sorted by time. Messages that are
// already in the list stay as they are.
void insertLogContext(QList<LogEntry>& list, qsizetype index, const LogContext& context);

#endif // LOG_CONTEXT_H

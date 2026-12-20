#ifndef CHAT_LOG_SEARCH_H
#define CHAT_LOG_SEARCH_H

#include <QList>
#include <QString>
#include <atomic>
#include "core/models/message_query.h"
#include "log_file.h"

struct LogSearchRequest {
    MessageQuery query;
    LogPaths paths;
    int limit = 1000;
    KickBadges kickBadges;
};

struct LogSearchResult {
    QList<LogEntry> entries;  // Oldest first
    bool limited = false;     // There are older matches
};

// Finds the newest matching messages and speech in the files written by ChatLogger, by their text
// or their translation. Where a message is in both logs, the raw one is used. Blocks, so call it from a worker thread.
LogSearchResult searchChatLogs(const LogSearchRequest& request, const std::atomic_bool& cancelled);

#endif // CHAT_LOG_SEARCH_H

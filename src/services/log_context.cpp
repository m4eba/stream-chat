#include "log_context.h"
#include "log_translations.h"
#include "log_window.h"
#include <algorithm>

namespace {

// Without any logging at the time of the anchor there can still be messages from some other time
constexpr int MAX_GAP_SECONDS = 30 * 60;
constexpr int MAX_OTHER_GAP_SECONDS = 2 * 60;

qsizetype find(const QList<LogEntry>& list, const LogEntry& entry)
{
    const auto it = std::find_if(list.begin(), list.end(), [&](const LogEntry& other) { return isSameEntry(other, entry); });
    return it == list.end() ? -1 : it - list.begin();
}

// Messages of one kind around the anchor. It can be of the other kind, or not in the log itself,
// and then only messages that are this close to it count.
LogContext findInFiles(const QList<LogFile>& files, const LogEntry& anchor, int count, int maxGapSeconds,
                       const KickBadges& kickBadges)
{
    QList<LogEntry> found;
    for (const auto& file : files) found += LogWindow(file, kickBadges).around(anchor, count);
    found = mergeLogs(found);

    qsizetype before = find(found, anchor);
    qsizetype after = before + 1;
    if (before < 0) {
        const QDateTime time = anchor.message.timestamp();
        found.removeIf([&](const LogEntry& entry) {
            return qAbs(entry.message.timestamp().secsTo(time)) > maxGapSeconds;
        });
        before = after = std::count_if(found.begin(), found.end(), [&](const LogEntry& entry) {
            return entry.message.timestamp() <= time;
        });
    }
    const qsizetype start = qMax<qsizetype>(0, before - count);
    return {found.mid(start, before - start), found.mid(after, count)};
}

} // namespace

LogContext findLogContext(const LogEntry& anchor, int count, const LogPaths& paths, const KickBadges& kickBadges)
{
    const QDate date = anchor.message.timestamp().toLocalTime().date();
    const bool isSpeech = anchor.message.messageType() == MessageType::Speech;
    QList<LogFile> sameKind, otherKind, translations;
    auto files = logFiles(anchor.channel, paths);
    std::stable_sort(files.begin(), files.end(), [](const LogFile& a, const LogFile& b) { return a.date < b.date; });
    for (const auto& file : std::as_const(files)) {
        if (qAbs(file.date.daysTo(date)) > 1) continue;
        if (!file.language.isEmpty()) translations.append(file);
        else ((file.kind == LogFile::Kind::Speech) == isSpeech ? sameKind : otherKind).append(file);
    }

    // Counted on their own, so that a busy chat leaves room for what was said
    LogContext context = findInFiles(sameKind, anchor, count, MAX_GAP_SECONDS, kickBadges);
    const LogContext other = findInFiles(otherKind, anchor, count, MAX_OTHER_GAP_SECONDS, kickBadges);
    context.before = mergeLogs(context.before + other.before);
    context.after = mergeLogs(context.after + other.after);
    addTranslations(context.before, translations);
    addTranslations(context.after, translations);
    return context;
}

void insertLogContext(QList<LogEntry>& list, qsizetype index, const LogContext& context)
{
    qsizetype position = index;
    for (const auto& entry : context.after) {
        if (const auto known = find(list, entry); known >= 0) {
            position = qMax(position, known);
            continue;
        }
        while (position + 1 < list.size() && list[position + 1].message.timestamp() < entry.message.timestamp()) ++position;
        list.insert(++position, entry);
    }
    position = index;
    for (auto it = context.before.rbegin(); it != context.before.rend(); ++it) {
        if (const auto known = find(list, *it); known >= 0) {
            position = qMin(position, known);
            continue;
        }
        while (position > 0 && list[position - 1].message.timestamp() > it->message.timestamp()) --position;
        list.insert(position, *it);
    }
}

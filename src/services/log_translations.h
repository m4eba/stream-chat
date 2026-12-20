#ifndef LOG_TRANSLATIONS_H
#define LOG_TRANSLATIONS_H

#include "log_file.h"

// ChatLogger saves translations in files of their own. They have the time of their original, and
// its name in front if it is a chat message, but can be in another order.

// Adds the saved translations to messages that don't have one yet. The files can be of any kind
// and day, only those that are needed are read.
void addTranslations(QList<LogEntry>& entries, const QList<LogFile>& files);

// The messages that these lines of a file with translations belong to, with the translation in
// them. The originals are the files of the same day, and the first one that has the message is
// used. A line without an original only has the translation.
QList<LogEntry> originalsOf(const QList<LogEntry>& translations, const LogFile& file,
                            const QList<LogFile>& originals, const KickBadges& kickBadges);

#endif // LOG_TRANSLATIONS_H

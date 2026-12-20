#ifndef FIND_PROGRAM_H
#define FIND_PROGRAM_H

#include <QDir>
#include <QStandardPaths>

// Apps started from the desktop often have a shorter PATH than a terminal. Empty if not found
inline QString findProgram(const QString& name)
{
    const QString program = QStandardPaths::findExecutable(name);
    if (!program.isEmpty()) return program;
    return QStandardPaths::findExecutable(name, {QDir::homePath() + "/.local/bin", QDir::homePath() + "/bin",
                                                 "/usr/local/bin", "/opt/homebrew/bin"});
}

#endif // FIND_PROGRAM_H

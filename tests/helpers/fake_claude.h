#ifndef FAKE_CLAUDE_H
#define FAKE_CLAUDE_H

#include <QDir>
#include <QFile>
#include "services/settings_manager.h"

// Puts a "claude" in the PATH that answers with these translations, and chooses it for translating.
// The test needs use_translation_server() in its CMakeLists.txt
inline void useFakeClaude(const QString& root, const QString& translations)
{
    const QString dir = root + "/bin";
    QDir().mkpath(dir);
    QFile file(dir + "/claude");
    if (!file.open(QIODevice::WriteOnly)) qFatal("Can't write the fake claude");
    file.write("#!/bin/sh\ncat > /dev/null\n"
               "echo '{\"is_error\": false, \"structured_output\": {\"translations\": " + translations.toUtf8() + "}}'\n");
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QByteArray path = qgetenv("PATH");
    if (!path.startsWith(dir.toUtf8() + ":")) qputenv("PATH", dir.toUtf8() + ":" + path);
    qputenv("STREAMCHAT_TRANSLATION_SERVER", TRANSLATION_SERVER);
    SettingsManager::instance()->setTranslationBackend(TranslationBackend::ClaudeCodeCli);
    SettingsManager::instance()->setTranslationLanguage("English");
}

#endif // FAKE_CLAUDE_H

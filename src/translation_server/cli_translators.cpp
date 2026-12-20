#include "cli_translators.h"
#include "core/find_program.h"
#include <QFile>
#include <QJsonDocument>
#include <QTimer>

CliTranslator::CliTranslator(const QString& name, const QString& program, const QString& model, QObject* parent)
    : ServiceTranslator(parent)
    , m_name(name)
    , m_program(program)
    , m_model(model)
{
}

CliTranslator::~CliTranslator()
{
    m_process.disconnect(this);
    if (m_process.state() == QProcess::NotRunning) return;
    m_process.kill();
    m_process.waitForFinished(1000);
}

void CliTranslator::translate(const TranslationRequest& request, Callback callback)
{
    const QString program = findProgram(m_program);
    if (program.isEmpty() || !m_directory.isValid()) {
        QTimer::singleShot(0, this, [this, callback] {
            callback({{}, m_name + " is not installed (no \"" + m_program + "\" found)"});
        });
        return;
    }

    connect(&m_process, &QProcess::finished, this, [this, request, callback](int exitCode, QProcess::ExitStatus status) {
        QString error;
        qint64 tokens = 0;
        const QJsonObject result = answer(m_process.readAllStandardOutput(), error, tokens);
        if (error.isEmpty() && (exitCode != 0 || status != QProcess::NormalExit)) {
            const QString details = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
            error = details.isEmpty() ? "failed" : details.section('\n', -1).left(200);
        }
        TranslationResult translated = error.isEmpty() ? parseAnswer(result, request)
                                                       : TranslationResult{{}, m_name + ": " + error};
        translated.tokens = tokens;
        callback(translated);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this, callback](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) callback({{}, m_name + ": " + m_process.errorString()});
    });
    QTimer::singleShot(TIMEOUT, &m_process, &QProcess::kill);

    m_process.setWorkingDirectory(m_directory.path());
    m_process.start(program, arguments(request));
    m_process.write(standardInput(request).toUtf8());
    m_process.closeWriteChannel();
}

// --- Claude Code ---

ClaudeCodeTranslator::ClaudeCodeTranslator(const QString& model, QObject* parent, const QString& program)
    : CliTranslator("Claude Code", program, model, parent)
{
}

QStringList ClaudeCodeTranslator::arguments(const TranslationRequest& request)
{
    return {"-p",
            "--model", m_model,
            "--effort", "low",
            "--system-prompt", instructions(request),
            "--json-schema", QString::fromUtf8(QJsonDocument(answerSchema()).toJson(QJsonDocument::Compact)),
            "--output-format", "json",
            "--tools", "",
            "--safe-mode",
            "--strict-mcp-config",
            "--no-session-persistence"};
}

QString ClaudeCodeTranslator::standardInput(const TranslationRequest& request) const
{
    return input(request);
}

QJsonObject ClaudeCodeTranslator::answer(const QByteArray& output, QString& error, qint64& tokens) const
{
    const QJsonObject result = QJsonDocument::fromJson(output).object();
    if (result["is_error"].toBool()) error = result["result"].toString("failed").left(200);
    tokens = result["usage"]["output_tokens"].toInteger();
    return result["structured_output"].toObject();
}

// --- Codex ---

CodexCliTranslator::CodexCliTranslator(const QString& model, QObject* parent, const QString& program)
    : CliTranslator("Codex", program, model, parent)
{
}

QStringList CodexCliTranslator::arguments(const TranslationRequest&)
{
    const QString schemaFile = m_directory.filePath("schema.json");
    QFile file(schemaFile);
    if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(answerSchema()).toJson());

    QStringList arguments{"exec",
                          "--model", m_model,
                          "--sandbox", "read-only",
                          "--skip-git-repo-check",
                          "--ephemeral",
                          "--ignore-user-config",
                          "--ignore-rules",
                          "--output-schema", schemaFile,
                          "--output-last-message", answerFile()};
    for (const char* feature : {"shell_tool", "unified_exec", "apps", "plugins", "browser_use", "computer_use"})
        arguments << "--disable" << feature;
    return arguments << "-";
}

QString CodexCliTranslator::standardInput(const TranslationRequest& request) const
{
    return instructions(request) + "\n\n" + input(request);
}

QJsonObject CodexCliTranslator::answer(const QByteArray&, QString&, qint64&) const
{
    QFile file(answerFile());
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

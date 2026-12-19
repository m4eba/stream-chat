#ifndef CLI_TRANSLATORS_H
#define CLI_TRANSLATORS_H

#include <QProcess>
#include <QTemporaryDir>
#include "service_translator.h"

/**
 * Runs a coding agent once for each request, which uses the subscription it is
 * signed in with. The texts come from strangers, so the agents get no tools, no
 * user configuration and an empty working directory.
 */
class CliTranslator : public ServiceTranslator {
    Q_OBJECT

public:
    ~CliTranslator() override;
    void translate(const TranslationRequest& request, Callback callback) override;

protected:
    CliTranslator(const QString& name, const QString& program, const QString& model, QObject* parent);

    virtual QStringList arguments(const TranslationRequest& request) = 0;
    virtual QString standardInput(const TranslationRequest& request) const = 0;
    // Tokens stays 0 if the program doesn't tell
    virtual QJsonObject answer(const QByteArray& output, QString& error, qint64& tokens) const = 0;

    const QString m_name;
    const QString m_program;
    const QString m_model;
    QTemporaryDir m_directory;

private:
    static constexpr int TIMEOUT = 60 * 1000;

    QProcess m_process;
};

// claude -p
class ClaudeCodeTranslator : public CliTranslator {
    Q_OBJECT

public:
    explicit ClaudeCodeTranslator(const QString& model, QObject* parent = nullptr, const QString& program = "claude");

protected:
    QStringList arguments(const TranslationRequest& request) override;
    QString standardInput(const TranslationRequest& request) const override;
    QJsonObject answer(const QByteArray& output, QString& error, qint64& tokens) const override;
};

// codex exec
class CodexCliTranslator : public CliTranslator {
    Q_OBJECT

public:
    explicit CodexCliTranslator(const QString& model, QObject* parent = nullptr, const QString& program = "codex");

protected:
    QStringList arguments(const TranslationRequest& request) override;
    QString standardInput(const TranslationRequest& request) const override;
    QJsonObject answer(const QByteArray& output, QString& error, qint64& tokens) const override;

private:
    QString answerFile() const { return m_directory.filePath("answer.json"); }
};

#endif // CLI_TRANSLATORS_H

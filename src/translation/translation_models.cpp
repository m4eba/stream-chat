#include "translation_models.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QVersionNumber>
#include "core/find_program.h"
#include "core/shared_network.h"

namespace {

constexpr int TIMEOUT = 15 * 1000;

struct Model {
    QString name;
    QString family;  // Such as "sonnet"
    QVersionNumber version;
};

// No family if it isn't meant for texts, or can't be used like the others
Model parseModel(const QString& name)
{
    static const QRegularExpression gpt("^gpt-(\\d+(?:\\.\\d+)*)(-[a-z]+)?$");
    static const QRegularExpression claude("^claude-([a-z]+)-(\\d+(?:-\\d{1,2})?)(?:-\\d{8})?$");
    static const QStringList special = {"-pro", "-codex", "-cyber"};

    if (const auto match = gpt.match(name); match.hasMatch()) {
        const auto version = QVersionNumber::fromString(match.captured(1));
        if (version.majorVersion() < 5 || special.contains(match.captured(2))) return {};
        return {name, "gpt" + match.captured(2), version};
    }
    if (const auto match = claude.match(name); match.hasMatch())
        return {name, match.captured(1), QVersionNumber::fromString(match.captured(2).replace('-', '.'))};
    return {};
}

// The default's family is first, the others are sorted by version
QStringList newestOfEachFamily(const QStringList& names, const QString& defaultFamily)
{
    QList<Model> newest;
    for (const QString& name : names) {
        const Model model = parseModel(name);
        if (model.family.isEmpty()) continue;
        const auto known = std::find_if(newest.begin(), newest.end(),
                                        [&](const Model& other) { return other.family == model.family; });
        if (known == newest.end()) newest.append(model);
        else if (known->version < model.version) *known = model;
    }
    std::stable_sort(newest.begin(), newest.end(), [&](const Model& a, const Model& b) {
        if ((a.family == defaultFamily) != (b.family == defaultFamily)) return a.family == defaultFamily;
        return a.version > b.version;
    });

    QStringList result;
    for (const Model& model : std::as_const(newest)) result.append(model.name);
    return result;
}

bool canTranslate(const QJsonObject& model)
{
    if (model.contains("visibility") && model["visibility"] != "list") return false;  // Codex
    if (!model["shutdown_date"].toString().isEmpty()) return false;  // OpenAI
    const QJsonObject capabilities = model["capabilities"].toObject();  // Claude
    return capabilities["structured_outputs"]["supported"].toBool(true)
        && capabilities["effort"]["low"]["supported"].toBool(true);
}

}  // namespace

TranslationModels::TranslationModels(QObject* parent, const QUrl& openAiUrl, const QUrl& claudeUrl)
    : QObject(parent)
    , m_openAiUrl(openAiUrl)
    , m_claudeUrl(claudeUrl)
{
}

void TranslationModels::update(TranslationBackend backend, const QString& apiKey)
{
    if (backend == TranslationBackend::CodexCli) return askCodex();

    const QByteArray variable = SettingsManager::translationKeyVariable(backend);
    if (variable.isEmpty()) return;
    const QString key = apiKey.trimmed().isEmpty() ? qEnvironmentVariable(variable) : apiKey.trimmed();
    if (key.isEmpty()) return;

    if (backend == TranslationBackend::OpenAiApi) {
        QNetworkRequest http(m_openAiUrl);
        http.setRawHeader("Authorization", "Bearer " + key.toUtf8());
        request(backend, http);
    } else {
        QNetworkRequest http(m_claudeUrl);
        http.setRawHeader("x-api-key", key.toUtf8());
        http.setRawHeader("anthropic-version", "2026-10-21");
        request(backend, http);
    }
}

void TranslationModels::request(TranslationBackend backend, QNetworkRequest request)
{
    request.setTransferTimeout(TIMEOUT);
    // Never send the key anywhere else
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto* reply = sharedNetworkManager()->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, backend] {
        if (reply->error() == QNetworkReply::NoError) read(backend, reply->readAll());
        else qWarning() << "Can't get the models for translating:" << reply->errorString();
    });
}

void TranslationModels::askCodex()
{
    const QString program = findProgram("codex");
    if (program.isEmpty()) return;
    auto* process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        if (exitCode == 0 && status == QProcess::NormalExit)
            read(TranslationBackend::CodexCli, process->readAllStandardOutput());
        process->deleteLater();
    });
    QTimer::singleShot(TIMEOUT, process, &QProcess::kill);
    process->start(program, {"debug", "models"}, QIODevice::ReadOnly);
}

void TranslationModels::read(TranslationBackend backend, const QByteArray& answer)
{
    const QJsonObject response = QJsonDocument::fromJson(answer).object();
    const bool codex = backend == TranslationBackend::CodexCli;
    QStringList names;
    const QJsonArray models = response[codex ? "models" : "data"].toArray();
    for (const QJsonValue& model : models)
        if (canTranslate(model.toObject())) names.append(model[codex ? "slug" : "id"].toString());

    auto* settings = SettingsManager::instance();
    const QString family = parseModel(settings->suggestedTranslationModels(backend).first()).family;
    const QStringList newest = newestOfEachFamily(names, family);
    if (newest.isEmpty() || newest == settings->suggestedTranslationModels(backend)) return;
    settings->setSuggestedTranslationModels(backend, newest);
    emit updated(backend);
}

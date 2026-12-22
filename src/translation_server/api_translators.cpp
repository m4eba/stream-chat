#include "api_translators.h"
#include "core/shared_network.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>

ApiTranslator::ApiTranslator(const QString& name, const QString& apiKey, const QString& model, const QUrl& url,
                             QObject* parent)
    : ServiceTranslator(parent)
    , m_name(name)
    , m_apiKey(apiKey)
    , m_model(model)
    , m_url(url)
{
}

ApiTranslator::~ApiTranslator()
{
    if (!m_reply) return;
    m_reply->disconnect(this);
    m_reply->abort();
}

void ApiTranslator::translate(const TranslationRequest& request, Callback callback)
{
    if (m_apiKey.isEmpty()) {
        QTimer::singleShot(0, this, [this, callback] {
            callback({{}, "Enter the " + m_name + " API key in Settings → Captions & Translation"});
        });
        return;
    }

    QNetworkRequest http(m_url);
    http.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    http.setTransferTimeout(30 * 1000);
    // Never send the key anywhere else
    http.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    prepare(http);

    m_reply = sharedNetworkManager()->post(http, QJsonDocument(body(request)).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, [this, request, callback] { callback(read(m_reply, request)); });
}

TranslationResult ApiTranslator::read(QNetworkReply* reply, const TranslationRequest& request) const
{
    const QJsonObject response = QJsonDocument::fromJson(reply->readAll()).object();
    if (reply->error() != QNetworkReply::NoError) {
        const QString message = response["error"].toObject()["message"].toString();
        return {{}, m_name + ": " + (message.isEmpty() ? reply->errorString() : message)};
    }

    QString error;
    const QString text = answer(response, error);
    if (!error.isEmpty()) return {{}, m_name + ": " + error};
    TranslationResult result = parseAnswer(QJsonDocument::fromJson(text.toUtf8()).object(), request);
    result.tokens = response["usage"]["output_tokens"].toInteger();
    return result;
}

// --- OpenAI ---

OpenAiTranslator::OpenAiTranslator(const QString& apiKey, const QString& model, QObject* parent, const QUrl& url)
    : ApiTranslator("OpenAI", apiKey, model, url, parent)
{
}

void OpenAiTranslator::prepare(QNetworkRequest& request) const
{
    request.setRawHeader("Authorization", "Bearer " + m_apiKey.toUtf8());
}

QJsonObject OpenAiTranslator::body(const TranslationRequest& request) const
{
    return {
        {"model", m_model},
        {"instructions", instructions(request)},
        {"input", input(request)},
        {"store", false},
        // The larger models can't work without reasoning
        {"reasoning", QJsonObject{{"effort", m_model.contains("luna") || m_model.contains("terra") ? "none" : "low"}}},
        {"text", QJsonObject{{"format", QJsonObject{
            {"type", "json_schema"}, {"name", "translations"}, {"strict", true}, {"schema", answerSchema()}}}}}};
}

QString OpenAiTranslator::answer(const QJsonObject& response, QString& error) const
{
    QString text;
    const QJsonArray output = response["output"].toArray();
    for (const QJsonValue& item : output) {
        const QJsonArray content = item["content"].toArray();
        for (const QJsonValue& part : content) {
            if (part["type"] == "output_text") text += part["text"].toString();
            if (part["type"] == "refusal") error = "declined to translate this";
        }
    }
    if (text.isEmpty() && error.isEmpty()) error = "empty answer";
    return text;
}

// --- Claude ---

ClaudeTranslator::ClaudeTranslator(const QString& apiKey, const QString& model, QObject* parent, const QUrl& url)
    : ApiTranslator("Claude", apiKey, model, url, parent)
{
}

// Lets another model answer if this one's safeguards decline, e.g. because of
// rude chat messages. Only these models accept the option
bool ClaudeTranslator::hasRefusalFallback() const
{
    static const QRegularExpression since5("^claude-(opus|sonnet|fable)-([5-9]|\\d\\d)");
    return since5.match(m_model).hasMatch() && m_model != "claude-sonnet-5";
}

void ClaudeTranslator::prepare(QNetworkRequest& request) const
{
    request.setRawHeader("x-api-key", m_apiKey.toUtf8());
    request.setRawHeader("anthropic-version", "2026-10-21");
    if (hasRefusalFallback()) request.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
}

QJsonObject ClaudeTranslator::body(const TranslationRequest& request) const
{
    QJsonObject body{
        {"model", m_model},
        {"max_tokens", 16000},
        {"system", instructions(request)},
        {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", input(request)}}}},
        {"output_config", QJsonObject{
            {"effort", "low"},
            {"format", QJsonObject{{"type", "json_schema"}, {"schema", answerSchema()}}}}}};
    if (hasRefusalFallback()) body["fallbacks"] = "default";
    return body;
}

QString ClaudeTranslator::answer(const QJsonObject& response, QString& error) const
{
    if (response["stop_reason"] == "refusal") {
        error = "declined to translate this";
        return {};
    }
    QString text;
    const QJsonArray content = response["content"].toArray();
    for (const QJsonValue& block : content)
        if (block["type"] == "text") text += block["text"].toString();
    if (text.isEmpty()) error = "empty answer";
    return text;
}

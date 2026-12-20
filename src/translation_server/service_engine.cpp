#include "service_engine.h"
#include <QJsonArray>

namespace {

QStringList stringsOf(const QJsonValue& array)
{
    QStringList strings;
    const QJsonArray values = array.toArray();
    for (const QJsonValue& value : values) strings.append(value.toString());
    return strings;
}

QString titleOf(const QString& service)
{
    if (service == "openai") return "OpenAI API";
    if (service == "claude") return "Claude API";
    return service == "codex" ? "Codex" : "Claude Code";
}

}  // namespace

ServiceEngine::ServiceEngine(const Options& options, EventHandler onEvent)
    : m_options(options)
    , m_onEvent(std::move(onEvent))
{
    m_onEvent({{"event", "ready"}, {"device", titleOf(options.service)}});
}

ServiceEngine::~ServiceEngine()
{
    for (const Request& request : std::as_const(m_requests)) delete request.translator;
}

void ServiceEngine::handle(const Frames::Frame& frame)
{
    const QJsonObject message = frame.json();
    const qint64 id = message["id"].toInteger();
    if (message["command"] == "cancel") delete take(id).translator;
    if (message["command"] == "translate" && !m_requests.contains(id)) translate(id, message);
}

void ServiceEngine::translate(qint64 id, const QJsonObject& message)
{
    const TranslationRequest request{stringsOf(message["texts"]), stringsOf(message["context"]),
                                     message["language"].toString()};
    auto* translator = ServiceTranslator::create(m_options.service, m_options.model, m_options.apiKey);
    if (!translator) {
        m_onEvent({{"event", "translated"}, {"id", id}, {"error", "Unknown service " + m_options.service}});
        return;
    }
    if (m_requests.isEmpty()) m_workTime.begin();
    m_requests.insert(id, {translator, request.texts.size()});
    translator->translate(request, [this, id](const TranslationResult& result) {
        take(id).translator->deleteLater();  // It is calling this
        m_tokens += result.tokens;
        QJsonObject event{{"event", "translated"}, {"id", id},
                          {"translations", QJsonArray::fromStringList(result.translations)}};
        if (!result.error.isEmpty()) event["error"] = result.error;
        m_onEvent(event);
    });
}

ServiceEngine::Request ServiceEngine::take(qint64 id)
{
    if (!m_requests.contains(id)) return {};
    const Request request = m_requests.take(id);
    if (m_requests.isEmpty()) m_workTime.end();
    return request;
}

ModelEngine::Work ServiceEngine::work()
{
    qint64 waiting = 0;
    for (const Request& request : std::as_const(m_requests)) waiting += request.texts;
    return {m_workTime.milliseconds(), m_tokens, waiting};
}

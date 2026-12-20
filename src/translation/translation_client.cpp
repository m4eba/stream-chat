#include "translation_client.h"
#include <QJsonArray>
#include <QTimer>
#include "core/caption_trace.h"
#include "core/find_program.h"
#include "local_models/frames.h"
#include "local_models/local_model.h"
#include "services/settings_manager.h"

namespace {

const QString MODEL_MISSING = "The translation model isn't downloaded. "
                              "Download it or choose another service in Settings → Captions & Translation";

QString apiKey(TranslationBackend backend)
{
    const QString key = SettingsManager::instance()->translationApiKey(backend);
    if (!key.isEmpty()) return key;
    if (backend == TranslationBackend::OpenAiApi) return qEnvironmentVariable("OPENAI_API_KEY");
    if (backend == TranslationBackend::ClaudeApi) return qEnvironmentVariable("ANTHROPIC_API_KEY");
    return {};
}

QString programProblem(const QString& name, const QString& program)
{
    if (!findProgram(program).isEmpty()) return {};
    return QString("%1 isn't installed (no \"%2\" found). Install it and sign in, or choose another service in "
                   "Settings → Captions & Translation").arg(name, program);
}

ModelServer::Config currentConfig()
{
    const auto* settings = SettingsManager::instance();
    const TranslationBackend backend = settings->translationBackend();
    if (backend == TranslationBackend::Local)
        return {LocalModel::translation().path(), {}, settings->translationUsesGpu()};

    return {settings->translationModel(backend), {}, false, SettingsManager::translationBackendName(backend),
            apiKey(backend)};
}

}  // namespace

TranslationClient* TranslationClient::s_instance = nullptr;

TranslationClient* TranslationClient::instance()
{
    if (!s_instance) s_instance = new TranslationClient();
    return s_instance;
}

void TranslationClient::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

TranslationClient::TranslationClient()
    : m_server({"StreamChatTranslator", "STREAMCHAT_TRANSLATION_SERVER", "translation",
                MODEL_MISSING, &currentConfig})
{
    connect(&m_server, &ModelServer::ready, this, [this] {
        for (qint64 id : m_requests.keys()) send(id);
    });
    connect(&m_server, &ModelServer::eventReceived, this, &TranslationClient::onEvent);
    connect(&m_server, &ModelServer::failed, this, &TranslationClient::onFailed);
}

QString TranslationClient::problem()
{
    const TranslationBackend backend = SettingsManager::instance()->translationBackend();
    switch (backend) {
        case TranslationBackend::OpenAiApi:
        case TranslationBackend::ClaudeApi:
            if (!apiKey(backend).isEmpty()) return {};
            return QString("There is no API key for %1. Enter one or choose another service in "
                           "Settings → Captions & Translation")
                .arg(backend == TranslationBackend::OpenAiApi ? "ChatGPT" : "Claude");
        case TranslationBackend::CodexCli:
            return programProblem("Codex", "codex");
        case TranslationBackend::ClaudeCodeCli:
            return programProblem("Claude Code", "claude");
        case TranslationBackend::Local:
            return LocalModel::translation().isInstalled() ? QString() : MODEL_MISSING;
        case TranslationBackend::Whisper:
            return "Whisper only translates what is said in streams, not chats. "
                   "Choose another service in Settings → Captions & Translation";
    }
    return {};
}

qint64 TranslationClient::translate(const TranslationRequest& request, Translator::Callback callback)
{
    const qint64 id = ++m_lastId;
    m_requests.insert(id, {request, std::move(callback)});
    const bool possible = SettingsManager::instance()->translationBackend() != TranslationBackend::Whisper;
    if (possible && m_server.isReady()) send(id);
    QTimer::singleShot(0, this, [this, id, possible] {
        if (!m_requests.contains(id)) return;
        if (!possible) return onFailed(problem());
        m_server.setNeeded(true);
        // It waits before it tries again
        if (!m_server.isReady() && !m_server.isStarting()) onFailed(m_server.status());
    });
    return id;
}

void TranslationClient::cancel(qint64 id)
{
    if (!m_requests.remove(id)) return;
    if (m_server.isReady()) Frames::sendJson(m_server.socket(), {{"command", "cancel"}, {"id", id}});
    updateNeeded();
}

void TranslationClient::keepLoaded(const QObject* user, bool keep)
{
    if (keep == m_users.contains(user)) return;
    if (keep) m_users.insert(user);
    else m_users.remove(user);
    updateNeeded();
}

void TranslationClient::updateNeeded()
{
    m_server.setNeeded(!m_requests.isEmpty() || !m_users.isEmpty());
}

void TranslationClient::send(qint64 id)
{
    m_requests[id].sent = ModelStats::now();
    const TranslationRequest& request = m_requests[id].request;
    const QJsonObject command{{"command", "translate"}, {"id", id}, {"language", request.language},
                              {"texts", QJsonArray::fromStringList(request.texts)},
                              {"context", QJsonArray::fromStringList(request.context)},
                              {"contextTranslations", QJsonArray::fromStringList(request.contextTranslations)}};
    CaptionTrace::write("translate", command);
    Frames::sendJson(m_server.socket(), command);
}

void TranslationClient::onEvent(const QJsonObject& event)
{
    const Pending pending = m_requests.take(event["id"].toInteger());
    updateNeeded();
    if (!pending.callback) return;  // Cancelled
    ModelStats& stats = m_server.stats();
    stats.problem = event["error"].toString();
    if (!stats.problem.isEmpty()) return pending.callback({{}, stats.problem});
    stats.delays.add(double(ModelStats::now() - pending.sent) / 1000);
    stats.results += int(pending.request.texts.size());

    TranslationResult result;
    const QJsonArray translations = event["translations"].toArray();
    for (const QJsonValue& translation : translations) result.translations.append(translation.toString());
    if (result.translations.size() != pending.request.texts.size()) result = {{}, "The translation is incomplete"};
    pending.callback(result);
}

void TranslationClient::onFailed(const QString& error)
{
    const auto requests = std::exchange(m_requests, {});
    updateNeeded();
    for (const Pending& pending : requests) pending.callback({{}, error});
}

ServerTranslator::ServerTranslator(TranslationClient* server, QObject* parent)
    : Translator(parent)
    , m_server(server)
{
}

ServerTranslator::~ServerTranslator()
{
    if (m_server) m_server->cancel(m_request);
}

void ServerTranslator::translate(const TranslationRequest& request, Callback callback)
{
    m_request = m_server->translate(request, std::move(callback));
}

Translator* ServerTranslator::create(QObject* parent)
{
    return new ServerTranslator(TranslationClient::instance(), parent);
}

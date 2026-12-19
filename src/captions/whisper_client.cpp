#include "whisper_client.h"
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "whisper/whisper_protocol.h"

namespace {

ModelServer::Config currentConfig()
{
    const auto* settings = SettingsManager::instance();
    const QString options = settings->speechLanguage() + (settings->speechStreaming() ? " streaming" : "");
    return {LocalModel::speech(settings->speechModel()).path(), options, settings->speechUsesGpu()};
}

}  // namespace

WhisperClient::WhisperClient(QObject* parent)
    : QObject(parent)
    , m_server({"StreamChatWhisper", "STREAMCHAT_WHISPER_SERVER", "speech recognition",
                "Download a speech model in Settings → Captions & Translation", &currentConfig})
{
    connect(&m_server, &ModelServer::statusChanged, this, &WhisperClient::statusChanged);
    connect(&m_server, &ModelServer::eventReceived, this, &WhisperClient::onEvent);
    connect(&m_server, &ModelServer::ready, this, [this] {
        for (quint32 stream : m_streams.keys()) sendOpen(stream);
    });
}

void WhisperClient::open(quint32 stream)
{
    m_streams.insert(stream, {});
    if (m_server.isReady()) sendOpen(stream);
    m_server.setNeeded(true);
}

void WhisperClient::close(quint32 stream)
{
    if (!m_streams.remove(stream)) return;
    if (m_server.isReady()) Frames::sendJson(m_server.socket(), {{"command", "close"}, {"stream", qint64(stream)}});
    if (m_streams.isEmpty()) m_server.setNeeded(false);
}

qint64 WhisperClient::addAudio(quint32 stream, const QByteArray& samples)
{
    const auto found = m_streams.find(stream);
    if (!m_server.isReady() || found == m_streams.end() || m_server.socket()->bytesToWrite() >= MAX_UNSENT) return -1;
    WhisperProtocol::sendAudio(m_server.socket(), stream, samples);
    const qint64 before = found->sent;
    found->sent += samples.size() / 2;
    const qint64 now = ModelStats::now();
    found->times.append({found->sent, now});
    while (found->times.first().second < now - TIMES_KEPT) found->times.removeFirst();
    return before;
}

void WhisperClient::sendOpen(quint32 stream)
{
    const auto* settings = SettingsManager::instance();
    m_streams[stream] = {};
    Frames::sendJson(m_server.socket(), {{"command", "open"}, {"stream", qint64(stream)},
                                         {"language", settings->speechLanguage()},
                                         {"streaming", settings->speechStreaming()}});
}

// How long after somebody said it. The audio comes in pieces of some seconds, so
// what counts is when its piece was sent
void WhisperClient::measure(Stream& stream, const QJsonObject& event)
{
    const auto secondsSince = [&stream](qint64 position) {
        const qint64 sample = position * WhisperProtocol::SAMPLE_RATE / 1000;
        for (const auto& [sent, time] : std::as_const(stream.times))
            if (sent >= sample) return double(ModelStats::now() - time) / 1000;
        return 0.0;
    };
    constexpr qint64 OVERLAP = 400;  // Phrases begin shortly before the speech in them
    const qint64 start = event["start"].toInteger();
    const qint64 end = event["end"].toInteger();
    ModelStats& stats = m_server.stats();
    if (start + OVERLAP >= stream.shown) stats.firstWords.add(secondsSince(start));
    stream.shown = qMax(stream.shown, end);
    if (event["event"] != "text") return;
    stats.delays.add(secondsSince(end));
    ++stats.results;
}

void WhisperClient::onEvent(const QJsonObject& event)
{
    const auto stream = quint32(event["stream"].toInteger());
    if (!m_streams.contains(stream)) return;
    if (event["event"] == "slow") ++m_server.stats().skips;
    else measure(m_streams[stream], event);

    if (event["event"] == "text") {
        emit textRecognized(stream, event["text"].toString(), event["language"].toString(),
                            event["start"].toInteger(), event["end"].toInteger(), event["age"].toInt());
    } else if (event["event"] == "preview") {
        emit textPreviewed(stream, event["text"].toString(), event["certain"].toInt(), event["start"].toInteger());
    } else if (event["event"] == "slow") {
        emit audioSkipped(stream);
    }
}

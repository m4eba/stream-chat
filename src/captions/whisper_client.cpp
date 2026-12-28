#include "whisper_client.h"
#include <QJsonArray>
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "whisper/whisper_protocol.h"

namespace {

ModelServer::Config currentConfig()
{
    const auto* settings = SettingsManager::instance();
    const QString options = settings->speechStreaming() ? "streaming" : "";
    ModelServer::Config config{LocalModel::speech(settings->speechModel()).path(), options, settings->speechUsesGpu()};
    const LocalModel& speakers = LocalModel::speakers();
    if (settings->speakerColors() && config.gpu && speakers.isInstalled()) config.speakerModel = speakers.path();
    return config;
}

RecognizedText textOf(const QJsonObject& event)
{
    RecognizedText text{event["text"].toString(), event["language"].toString(), event["start"].toInteger(),
                        event["end"].toInteger()};
    const QJsonArray sentences = event["sentences"].toArray();
    for (const QJsonValue& sentence : sentences)
        text.sentences.append({sentence["length"].toInt(), sentence["end"].toInteger()});
    text.finished = event["event"] == "text";
    text.certain = event["certain"].toInt();
    return text;
}

QList<SpeakerTurns::Turn> turnsOf(const QJsonObject& event)
{
    QList<SpeakerTurns::Turn> result;
    const QJsonArray turns = event["turns"].toArray();
    for (const QJsonValue& turn : turns)
        result.append({turn["speaker"].toInt(), turn["start"].toInteger(), turn["end"].toInteger()});
    return result;
}

}  // namespace

WhisperClient::WhisperClient(QObject* parent)
    : QObject(parent)
    , m_server({"StreamChatWhisper", "STREAMCHAT_WHISPER_SERVER", "speech recognition",
                MODEL_MISSING, &currentConfig})
{
    connect(&m_server, &ModelServer::statusChanged, this, &WhisperClient::statusChanged);
    connect(&m_server, &ModelServer::eventReceived, this, &WhisperClient::onEvent);
    connect(&m_server, &ModelServer::stopped, this, &WhisperClient::dropTranslations);
    connect(&m_server, &ModelServer::ready, this, [this] {
        for (quint32 stream : m_streams.keys()) sendOpen(stream);
    });
}

void WhisperClient::open(quint32 stream, const Options& options)
{
    m_streams.insert(stream, {options});
    if (m_server.isReady()) sendOpen(stream);
    m_server.setNeeded(true);
}

void WhisperClient::change(quint32 stream, const Options& options)
{
    m_streams[stream].options = options;
    if (m_server.isReady()) sendOptions(stream);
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

void WhisperClient::translate(quint32 stream, const QString& id, const RecognizedText& text)
{
    m_streams[stream].translating.append(id);
    Frames::sendJson(m_server.socket(), {{"command", "translate"}, {"stream", qint64(stream)}, {"id", id},
                                         {"language", text.language}, {"start", text.start}, {"end", text.end}});
}

void WhisperClient::dropTranslations()
{
    const QList<quint32> streams = m_streams.keys();
    for (quint32 stream : streams) {
        const QStringList ids = std::exchange(m_streams[stream].translating, {});
        for (const QString& id : ids) emit translated(stream, id, {});
    }
}

void WhisperClient::sendOpen(quint32 stream)
{
    m_streams[stream] = {m_streams[stream].options};
    sendOptions(stream);
}

void WhisperClient::sendOptions(quint32 stream)
{
    const Options& options = m_streams[stream].options;
    Frames::sendJson(m_server.socket(), {{"command", "open"}, {"stream", qint64(stream)},
                                         {"language", options.language},
                                         {"streaming", SettingsManager::instance()->speechStreaming()},
                                         {"detection", options.detection}, {"ignored", options.ignored}});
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
    if (event["event"] == "text" || event["event"] == "preview") {
        measure(m_streams[stream], event);
        emit textRecognized(stream, textOf(event));
    } else if (event["event"] == "translated") {
        m_streams[stream].translating.removeOne(event["id"].toString());
        emit translated(stream, event["id"].toString(), event["text"].toString());
    } else if (event["event"] == "speakers") {
        emit speakersHeard(stream, turnsOf(event), event["until"].toInteger());
    } else if (event["event"] == "detection") {
        m_streams[stream].options.ignored = event["ignored"].toBool();
        emit detectionChanged(stream, event["ignored"].toBool());
    } else if (event["event"] == "heard") {
        Detection& detection = m_streams[stream].detection;
        if (event["speech"].isDouble()) detection.speech.add(event["speech"].toDouble());
        detection.tried = event["tried"].toInt();
        detection.understood = event["understood"].toInt();
        detection.slow = event["slow"].toBool();
    } else if (event["event"] == "slow") {
        ++m_server.stats().skips;
        emit audioSkipped(stream);
    }
}

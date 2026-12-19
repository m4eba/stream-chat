#include "recognizer.h"
#include <QFile>
#include "nemotron_recognizer.h"
#include "whisper_recognizer.h"

using WhisperProtocol::SAMPLE_RATE;

std::unique_ptr<ModelEngine> Recognizer::create(const Options& options, EventHandler onEvent)
{
    // Whisper's models have an older format
    QFile model(options.model);
    if (model.open(QIODevice::ReadOnly) && model.read(4) == "GGUF")
        return std::make_unique<NemotronRecognizer>(options, std::move(onEvent));
    return std::make_unique<WhisperRecognizer>(options, std::move(onEvent));
}

Recognizer::Recognizer(const Options& options, EventHandler onEvent)
    : m_options(options)
    , m_onEvent(std::move(onEvent))
{
}

void Recognizer::startThread()
{
    m_thread = std::thread(&Recognizer::run, this);
}

void Recognizer::stopThread()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_audioArrived.notify_all();
    m_thread.join();
}

void Recognizer::handle(const Frames::Frame& frame)
{
    if (frame.type == Frames::Type::Audio) {
        addAudio(WhisperProtocol::streamOf(frame), WhisperProtocol::samplesOf(frame));
        return;
    }
    const QJsonObject message = frame.json();
    const auto id = quint32(message["stream"].toInteger());
    if (message["command"] == "open") open(id, message["language"].toString("auto"), message["streaming"].toBool(true));
    else if (message["command"] == "close") close(id);
}

void Recognizer::open(quint32 id, const QString& language, bool streaming)
{
    const auto stream = createStream();
    stream->id = id;
    stream->language = language;
    stream->streaming = streaming;
    std::lock_guard lock(m_mutex);
    m_streams.insert(id, stream);
}

void Recognizer::close(quint32 id)
{
    std::lock_guard lock(m_mutex);
    if (const auto stream = m_streams.take(id)) stream->closed = true;
}

void Recognizer::addAudio(quint32 id, const QByteArray& samples)
{
    const auto* data = reinterpret_cast<const uchar*>(samples.constData());
    const qsizetype count = samples.size() / 2;
    {
        std::lock_guard lock(m_mutex);
        const auto stream = m_streams.value(id);
        if (!stream) return;
        stream->waiting.reserve(stream->waiting.size() + count);
        for (qsizetype i = 0; i < count; ++i)
            stream->waiting.push_back(qFromLittleEndian<qint16>(data + 2 * i) / 32768.0f);
        stream->received += count;
    }
    m_audioArrived.notify_all();
}

void Recognizer::run()
{
    if (!load()) return;

    std::vector<float> audio;
    qint64 skipped = 0;
    while (!m_stopping) {
        if (const auto stream = nextStream(audio, skipped)) {
            if (skipped > 0) m_onEvent({{"event", "slow"}, {"stream", qint64(stream->id)}});
            m_workTime.begin();
            hear(*stream, audio, skipped);
            m_workTime.end();
            m_heard += qint64(audio.size());
        } else {
            m_workTime.begin();
            idle();
            m_workTime.end();
        }
    }
}

// Waits a moment for audio. Null if there is none
std::shared_ptr<Recognizer::Stream> Recognizer::nextStream(std::vector<float>& audio, qint64& skipped)
{
    std::unique_lock lock(m_mutex);
    for (bool waited = false; !m_stopping; waited = true) {
        // Streams take turns: the next id after the last one, else the first
        std::shared_ptr<Stream> first, next;
        for (const auto& stream : std::as_const(m_streams)) {
            if (stream->waiting.size() < MIN_AUDIO) continue;
            if (!first || stream->id < first->id) first = stream;
            if (stream->id > m_lastStream && (!next || stream->id < next->id)) next = stream;
        }
        if (const auto stream = next ? next : first) {
            m_lastStream = stream->id;
            audio = std::exchange(stream->waiting, {});
            skipped = 0;
            if (audio.size() > size_t(MAX_WAITING_SECONDS * SAMPLE_RATE)) {
                skipped = qint64(audio.size()) - KEPT_SECONDS * SAMPLE_RATE;
                audio.erase(audio.begin(), audio.begin() + skipped);
            }
            return stream;
        }
        if (waited) break;
        m_audioArrived.wait_for(lock, std::chrono::milliseconds(50));
    }
    return nullptr;
}

ModelEngine::Work Recognizer::work()
{
    size_t waiting = 0;
    for (const auto& stream : streams()) {
        std::lock_guard lock(m_mutex);
        waiting = std::max(waiting, stream->waiting.size());
    }
    return {m_workTime.milliseconds(), m_heard * 1000 / SAMPLE_RATE, qint64(waiting) * 1000 / SAMPLE_RATE};
}

QList<std::shared_ptr<Recognizer::Stream>> Recognizer::streams()
{
    std::lock_guard lock(m_mutex);
    return m_streams.values();
}

void Recognizer::fail(const QString& error)
{
    m_onEvent({{"event", "error"}, {"message", error}});
}

void Recognizer::sendText(const Stream& stream, const Text& text)
{
    if (text.text.isEmpty() || stream.closed) return;
    m_onEvent({{"event", "text"}, {"stream", qint64(stream.id)}, {"text", text.text},
               {"language", QString::fromUtf8(text.language)},
               {"start", text.start * 1000 / SAMPLE_RATE}, {"end", text.end * 1000 / SAMPLE_RATE},
               {"age", (stream.received - text.start) * 1000 / SAMPLE_RATE}});
}

void Recognizer::sendPreview(const Stream& stream, const Text& text, int certain)
{
    if (text.text.isEmpty() || stream.closed) return;
    m_onEvent({{"event", "preview"}, {"stream", qint64(stream.id)}, {"text", text.text}, {"certain", certain},
               {"start", text.start * 1000 / SAMPLE_RATE}, {"end", text.end * 1000 / SAMPLE_RATE}});
}

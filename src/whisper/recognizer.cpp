#include "recognizer.h"
#include <QFile>
#include <QJsonArray>
#include <utility>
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
    if (message["command"] == "open") open(id, message);
    else if (message["command"] == "translate") addTranslation(message);
    else if (message["command"] == "close") close(id);
}

void Recognizer::open(quint32 id, const QJsonObject& options)
{
    std::lock_guard lock(m_mutex);
    auto& stream = m_streams[id];
    if (!stream) {
        stream = createStream();
        stream->id = id;
    }
    stream->newOptions = options;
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
    }
    m_audioArrived.notify_all();
}

void Recognizer::addTranslation(const QJsonObject& message)
{
    {
        std::lock_guard lock(m_mutex);
        const auto stream = m_streams.value(quint32(message["stream"].toInteger()));
        if (!stream) return;
        m_translations.append({stream, message["id"].toString(), message["language"].toString().toUtf8(),
                               message["start"].toInteger() * SAMPLE_RATE / 1000,
                               message["end"].toInteger() * SAMPLE_RATE / 1000});
    }
    m_audioArrived.notify_all();
}

Recognizer::Translation Recognizer::nextTranslation()
{
    std::lock_guard lock(m_mutex);
    while (!m_translations.isEmpty()) {
        Translation next = m_translations.takeFirst();
        if (!next.stream->closed) return next;
    }
    return {};
}

void Recognizer::run()
{
    ggml_backend_dev_t device = m_options.gpu ? gpu() : nullptr;
    if (!load(device)) return;
    // It would take half of a CPU
    if (device && !m_options.speakerModel.isEmpty()) m_speakers = SpeakerTracker::load(m_options.speakerModel);
    m_onEvent({{"event", "ready"},
               {"device", device ? QString::fromUtf8(ggml_backend_dev_description(device)) : QString("CPU")},
               {"gpuShare", device ? 1.0 : 0.0}});

    std::vector<float> audio;
    qint64 skipped = 0;
    while (!m_stopping) {
        if (const auto stream = nextStream(audio, skipped)) {
            if (skipped > 0) m_onEvent({{"event", "slow"}, {"stream", qint64(stream->id)}});
            m_workTime.begin();
            if (m_speakers && !stream->speakers.stream) trackSpeakers(*stream, {}, 0);  // So that the app waits for them
            hear(*stream, audio, skipped);
            if (m_speakers) trackSpeakers(*stream, audio, skipped);
            m_workTime.end();
            m_heard += qint64(audio.size());
        } else {
            m_workTime.begin();
            idle();
            m_workTime.end();
        }
    }
}

void Recognizer::trackSpeakers(Stream& stream, const std::vector<float>& audio, qint64 skipped)
{
    QJsonObject event = m_speakers->hear(stream.speakers, audio, skipped);
    if (event.isEmpty() || stream.closed) return;
    event["stream"] = qint64(stream.id);
    m_onEvent(event);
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
            if (stream->newOptions) {
                stream->options = *std::exchange(stream->newOptions, std::nullopt);
                stream->language = stream->options["language"].toString("auto");
                stream->changed = true;
            }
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
    QJsonArray sentences;
    for (const Sentence& sentence : text.sentences)
        sentences.append(QJsonObject{{"length", sentence.length}, {"end", sentence.end * 1000 / SAMPLE_RATE}});
    m_onEvent({{"event", "text"}, {"stream", qint64(stream.id)}, {"text", text.text},
               {"language", QString::fromUtf8(text.language)}, {"sentences", sentences},
               {"start", text.start * 1000 / SAMPLE_RATE}, {"end", text.end * 1000 / SAMPLE_RATE}});
}

void Recognizer::sendPreview(const Stream& stream, const Text& text, int certain)
{
    if (text.text.isEmpty() || stream.closed) return;
    m_onEvent({{"event", "preview"}, {"stream", qint64(stream.id)}, {"text", text.text}, {"certain", certain},
               {"language", QString::fromUtf8(text.language)},
               {"start", text.start * 1000 / SAMPLE_RATE}, {"end", text.end * 1000 / SAMPLE_RATE}});
}

void Recognizer::sendDetection(const Stream& stream, bool ignored)
{
    if (!stream.closed) m_onEvent({{"event", "detection"}, {"stream", qint64(stream.id)}, {"ignored", ignored}});
}

void Recognizer::sendHeard(const Stream& stream, std::optional<float> speech, int tried, int understood,
                           bool slow)
{
    if (stream.closed) return;
    m_onEvent({{"event", "heard"}, {"stream", qint64(stream.id)}, {"speech", speech ? QJsonValue(*speech) : QJsonValue()},
               {"tried", tried}, {"understood", understood}, {"slow", slow}});
}

void Recognizer::sendTranslation(const Translation& translation, const QString& text)
{
    if (translation.stream->closed) return;
    m_onEvent({{"event", "translated"}, {"stream", qint64(translation.stream->id)}, {"id", translation.id},
               {"text", text}});
}

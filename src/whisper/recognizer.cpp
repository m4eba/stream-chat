#include "recognizer.h"
#include <QRegularExpression>
#include <ggml-backend.h>
#include <whisper.h>
#include <algorithm>

using WhisperProtocol::SAMPLE_RATE;

struct Recognizer::Stream {
    quint32 id = 0;
    QByteArray language;  // Empty: detect it

    // Guarded by the recognizer's mutex
    std::vector<float> waiting;
    std::atomic<qint64> received{0};
    std::atomic<bool> closed{false};

    // Only used by the recognizer's thread
    std::unique_ptr<whisper_vad_context, VadDeleter> vad;
    std::vector<float> incomplete;  // Less than a window
    SpeechSegmenter segmenter;
    QByteArray detectedLanguage;
    QElapsedTimer languageAge;
    qint64 shown = 0;  // Samples whose text was sent, as a preview or finished
};

void Recognizer::WhisperDeleter::operator()(whisper_context* context) const { whisper_free(context); }
void Recognizer::VadDeleter::operator()(whisper_vad_context* context) const { whisper_vad_free(context); }

Recognizer::Recognizer(const Options& options, EventHandler onEvent)
    : m_options(options)
    , m_onEvent(std::move(onEvent))
    , m_thread(&Recognizer::run, this)
{
}

Recognizer::~Recognizer()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_audioArrived.notify_all();
    m_thread.join();
}

void Recognizer::open(quint32 id, const QString& language)
{
    auto stream = std::make_shared<Stream>();
    stream->id = id;
    if (language != "auto" && whisper_lang_id(language.toUtf8().constData()) >= 0)
        stream->language = language.toUtf8();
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

bool Recognizer::load()
{
    whisper_context_params params = whisper_context_default_params();
    const QByteArray path = m_options.model.toUtf8();

    if (m_options.gpu) {
        for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
            ggml_backend_dev_t device = ggml_backend_dev_get(i);
            const auto type = ggml_backend_dev_type(device);
            if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU) continue;
            params.use_gpu = true;
            m_whisper.reset(whisper_init_from_file_with_params(path.constData(), params));
            if (!m_whisper) break;  // For example not enough memory
            m_onEvent({{"event", "ready"}, {"device", QString::fromUtf8(ggml_backend_dev_description(device))}});
            return true;
        }
    }

    params.use_gpu = false;
    m_whisper.reset(whisper_init_from_file_with_params(path.constData(), params));
    if (!m_whisper) {
        m_onEvent({{"event", "error"}, {"message", "Can't load the speech model " + m_options.model}});
        return false;
    }
    m_onEvent({{"event", "ready"}, {"device", "CPU"}});
    return true;
}

void Recognizer::run()
{
    if (!load()) return;

    std::vector<float> audio;
    qint64 skipped = 0;
    while (!m_stopping) {
        if (const auto stream = nextStream(audio, skipped)) {
            if (!hear(*stream, audio, skipped)) return;
        } else {
            preview();
        }
    }
}

bool Recognizer::hear(Stream& stream, const std::vector<float>& audio, qint64 skipped)
{
    if (!stream.vad) {
        auto params = whisper_vad_default_context_params();
        params.n_threads = 1;
        params.use_gpu = false;
        stream.vad.reset(whisper_vad_init_from_file_with_params(m_options.vadModel.toUtf8().constData(), params));
        if (!stream.vad) {
            m_onEvent({{"event", "error"}, {"message", "Can't load " + m_options.vadModel}});
            return false;
        }
        whisper_vad_reset_state(stream.vad.get());  // It starts with what was in the memory before
    }
    if (skipped > 0) {
        skipped += stream.incomplete.size();
        stream.incomplete.clear();
        stream.segmenter.skip(skipped);
        whisper_vad_reset_state(stream.vad.get());
        m_onEvent({{"event", "slow"}, {"stream", qint64(stream.id)}});
    }
    process(stream, audio);
    return true;
}

// Waits a moment for audio. Null if there is none, so there is time for a preview
std::shared_ptr<Recognizer::Stream> Recognizer::nextStream(std::vector<float>& audio, qint64& skipped)
{
    std::unique_lock lock(m_mutex);
    for (bool waited = false; !m_stopping; waited = true) {
        // Streams take turns: the next id after the last one, else the first
        std::shared_ptr<Stream> first, next;
        for (const auto& stream : std::as_const(m_streams)) {
            if (stream->waiting.size() < SpeechSegmenter::WINDOW_SIZE) continue;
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

void Recognizer::process(Stream& stream, const std::vector<float>& audio)
{
    constexpr int WINDOW = SpeechSegmenter::WINDOW_SIZE;
    std::vector<float>& samples = stream.incomplete;
    samples.insert(samples.end(), audio.begin(), audio.end());
    const int windows = int(samples.size()) / WINDOW;
    if (windows == 0 || !whisper_vad_detect_speech_no_reset(stream.vad.get(), samples.data(), windows * WINDOW))
        return;

    const float* probabilities = whisper_vad_probs(stream.vad.get());
    const int count = std::min(windows, whisper_vad_n_probs(stream.vad.get()));
    for (int i = 0; i < count && !m_stopping && !stream.closed; ++i) {
        if (auto phrase = stream.segmenter.add(samples.data() + i * WINDOW, probabilities[i]))
            transcribe(stream, std::move(*phrase));
    }
    samples.erase(samples.begin(), samples.begin() + windows * WINDOW);
}

// Detecting takes as long as transcribing, so a clear result is kept for a while
QByteArray Recognizer::languageOf(Stream& stream, const std::vector<float>& samples)
{
    if (!stream.language.isEmpty()) return stream.language;
    if (!whisper_is_multilingual(m_whisper.get())) return "en";
    if (stream.languageAge.isValid() && stream.languageAge.elapsed() < 60 * 1000) return stream.detectedLanguage;

    std::vector<float> probabilities(whisper_lang_max_id() + 1);
    if (whisper_pcm_to_mel(m_whisper.get(), samples.data(), int(samples.size()), m_options.threads) != 0) return "en";
    const int id = whisper_lang_auto_detect(m_whisper.get(), 0, m_options.threads, probabilities.data());
    if (id < 0) return "en";
    stream.detectedLanguage = whisper_lang_str(id);
    if (probabilities[id] > 0.8f) stream.languageAge.start();
    else stream.languageAge.invalidate();
    return stream.detectedLanguage;
}

void Recognizer::transcribe(Stream& stream, SpeechSegmenter::Phrase phrase)
{
    const qint64 end = phrase.start + qint64(phrase.samples.size());
    stream.shown = end;
    const QByteArray language = languageOf(stream, phrase.samples);
    const QString text = recognize(std::move(phrase.samples), language, true);
    if (text.isEmpty() || stream.closed) return;

    m_onEvent({{"event", "text"}, {"stream", qint64(stream.id)}, {"text", text},
               {"language", QString::fromUtf8(language)},
               {"start", phrase.start * 1000 / SAMPLE_RATE}, {"end", end * 1000 / SAMPLE_RATE},
               {"age", (stream.received - phrase.start) * 1000 / SAMPLE_RATE}});
}

// Recognizes the phrase that waits longest for it, although somebody is still saying it
void Recognizer::preview()
{
    // Leaves half of the time to others
    if (m_sincePreview.isValid() && m_sincePreview.elapsed() < m_previewDuration) return;

    std::shared_ptr<Stream> stream;
    QByteArray language;
    qint64 unseen = PREVIEW_STEP - 1;
    {
        std::lock_guard lock(m_mutex);
        for (const auto& candidate : std::as_const(m_streams)) {
            const qint64 samples = candidate->segmenter.position() - candidate->shown;
            if (samples <= unseen || int(candidate->segmenter.unfinished().size()) < MIN_PREVIEW) continue;
            // The beginning of a phrase is too short to detect its language
            if (candidate->language.isEmpty() && !candidate->languageAge.isValid()) continue;
            stream = candidate;
            language = candidate->language.isEmpty() ? candidate->detectedLanguage : candidate->language;
            unseen = samples;
        }
    }
    if (!stream) return;

    m_sincePreview.start();
    stream->shown = stream->segmenter.position();
    const auto phrase = stream->segmenter.unfinished();
    const QString text = recognize(phrase, language, false);
    m_previewDuration = m_sincePreview.restart();
    if (!text.isEmpty() && !stream->closed)
        m_onEvent({{"event", "preview"}, {"stream", qint64(stream->id)},
                   {"start", (stream->shown - qint64(phrase.size())) * 1000 / SAMPLE_RATE},
                   {"end", stream->shown * 1000 / SAMPLE_RATE}, {"text", text}});
}

// Thorough: tries again if the result is doubtful. Empty if nothing was said
QString Recognizer::recognize(std::vector<float> samples, const QByteArray& language, bool thorough)
{
    // Whisper misses the last word without some silence after it, and wants at least a second
    samples.resize(std::max<size_t>(samples.size() + SAMPLE_RATE / 5, SAMPLE_RATE * 11 / 10), 0.0f);

    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.n_threads = m_options.threads;
    params.language = language.constData();
    params.no_context = true;
    params.no_timestamps = true;
    params.audio_ctx = AUDIO_CONTEXT;
    params.suppress_nst = true;  // No descriptions of sounds and music
    params.temperature_inc = thorough ? 0.4f : 0.0f;
    params.greedy.best_of = 2;
    // Nobody speaks faster, but Whisper sometimes repeats a word endlessly
    params.max_tokens = 5 + 8 * int(samples.size()) / SAMPLE_RATE;
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;
    params.abort_callback = [](void* stopping) { return static_cast<std::atomic<bool>*>(stopping)->load(); };
    params.abort_callback_user_data = &m_stopping;
    if (whisper_full(m_whisper.get(), params, samples.data(), int(samples.size())) != 0) return {};

    QString text;
    for (int i = 0; i < whisper_full_n_segments(m_whisper.get()); ++i) {
        if (whisper_full_get_segment_no_speech_prob(m_whisper.get(), i) > 0.6f) continue;
        text += QString::fromUtf8(whisper_full_get_segment_text(m_whisper.get(), i));
    }
    // Descriptions that still get through, like "(applause)" or "[MUSIC]"
    static const QRegularExpression sounds(R"(\([^)]*\)|\[[^\]]*\]|\*[^*]*\*|♪)");
    text = text.remove(sounds).simplified();
    static const QRegularExpression letter(R"([\p{L}\p{N}])");
    return text.contains(letter) ? text : QString();
}

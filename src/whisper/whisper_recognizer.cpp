#include "whisper_recognizer.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <whisper.h>
#include <algorithm>

using WhisperProtocol::SAMPLE_RATE;

struct WhisperRecognizer::WhisperStream : Stream {
    std::unique_ptr<whisper_vad_context, VadDeleter> vad;
    std::vector<float> incomplete;  // Less than a window
    SpeechSegmenter segmenter;
    QByteArray detectedLanguage;
    QElapsedTimer languageAge;
    qint64 shown = 0;   // Samples whose text was sent, as a preview or finished
    QString previewed;  // The last preview of the unfinished phrase
};

namespace {

// Without descriptions of sounds that still get through, like "(applause)" or "[MUSIC]"
QString cleaned(QString text)
{
    static const QRegularExpression sounds(R"(\([^)]*\)|\[[^\]]*\]|\*[^*]*\*|♪)");
    static const QRegularExpression letter(R"([\p{L}\p{N}])");
    text = text.remove(sounds).simplified();
    return text.contains(letter) ? text : QString();
}

// Length of the text until the first word that is another one in the previous text
int commonStart(const QString& previous, const QString& text)
{
    static const QRegularExpression word(R"([\p{L}\p{N}]+)");
    auto before = word.globalMatch(previous);
    auto now = word.globalMatch(text);
    int length = 0;
    while (before.hasNext() && now.hasNext()) {
        const QRegularExpressionMatch match = now.next();
        if (before.next().captured().compare(match.captured(), Qt::CaseInsensitive) != 0) return length;
        length = int(match.capturedEnd());
    }
    return now.hasNext() ? length : int(text.size());
}

bool isSentence(const QString& text)
{
    static const QRegularExpression end(R"([.?!。？！]["”»')]?$)");
    return text.contains(end) && !text.endsWith("...");
}

}  // namespace

void WhisperRecognizer::WhisperDeleter::operator()(whisper_context* context) const { whisper_free(context); }
void WhisperRecognizer::VadDeleter::operator()(whisper_vad_context* context) const { whisper_vad_free(context); }

WhisperRecognizer::WhisperRecognizer(const Options& options, EventHandler onEvent)
    : Recognizer(options, std::move(onEvent))
{
    whisper_log_set(&ModelEngine::logProblems, nullptr);
    startThread();
}

WhisperRecognizer::~WhisperRecognizer()
{
    stopThread();
}

bool WhisperRecognizer::load()
{
    whisper_context_params params = whisper_context_default_params();
    const QByteArray path = m_options.model.toUtf8();

    ggml_backend_dev_t device = m_options.gpu ? gpu() : nullptr;
    params.use_gpu = device != nullptr;
    m_whisper.reset(whisper_init_from_file_with_params(path.constData(), params));
    if (!m_whisper && device) {  // For example not enough memory
        device = nullptr;
        params.use_gpu = false;
        m_whisper.reset(whisper_init_from_file_with_params(path.constData(), params));
    }
    if (!m_whisper) {
        fail("Can't load the speech model " + m_options.model);
        return false;
    }

    // The first use takes seconds on a GPU, which is better done before there is audio
    if (device) {
        std::vector<float> noise(2 * SAMPLE_RATE);
        for (size_t i = 0; i < noise.size(); ++i) noise[i] = float(i * 7919 % 1000) / 5000.0f - 0.1f;
        WhisperStream stream;
        stream.language = "auto";
        recognize(noise, languageOf(stream, noise), Effort::Once);
        recognize(noise, "en", Effort::Thorough);
    }
    m_onEvent({{"event", "ready"},
               {"device", device ? QString::fromUtf8(ggml_backend_dev_description(device)) : QString("CPU")},
               {"gpuShare", device ? 1.0 : 0.0}});
    return true;
}

std::shared_ptr<Recognizer::Stream> WhisperRecognizer::createStream() const
{
    return std::make_shared<WhisperStream>();
}

void WhisperRecognizer::hear(Stream& base, const std::vector<float>& audio, qint64 skipped)
{
    auto& stream = static_cast<WhisperStream&>(base);
    if (!stream.vad) {
        auto params = whisper_vad_default_context_params();
        params.n_threads = 1;
        params.use_gpu = false;
        const QString model = QCoreApplication::applicationDirPath() + "/silero-vad.bin";
        stream.vad.reset(whisper_vad_init_from_file_with_params(model.toUtf8().constData(), params));
        if (!stream.vad) return fail("Can't load " + model);
        whisper_vad_reset_state(stream.vad.get());  // It starts with what was in the memory before
    }
    std::vector<float>& samples = stream.incomplete;
    if (skipped > 0) {
        stream.segmenter.skip(skipped + qint64(samples.size()));
        samples.clear();
        stream.previewed.clear();
        whisper_vad_reset_state(stream.vad.get());
    }

    constexpr int WINDOW = SpeechSegmenter::WINDOW_SIZE;
    samples.insert(samples.end(), audio.begin(), audio.end());
    const int windows = int(samples.size()) / WINDOW;
    if (windows == 0 || !whisper_vad_detect_speech_no_reset(stream.vad.get(), samples.data(), windows * WINDOW))
        return;

    const float* probabilities = whisper_vad_probs(stream.vad.get());
    const int count = std::min(windows, whisper_vad_n_probs(stream.vad.get()));
    for (int i = 0; i < count && !isStopping() && !stream.closed; ++i) {
        if (auto phrase = stream.segmenter.add(samples.data() + i * WINDOW, probabilities[i]))
            transcribe(stream, std::move(*phrase));
    }
    samples.erase(samples.begin(), samples.begin() + windows * WINDOW);
}

// Detecting takes as long as transcribing, so a clear result is kept for a while
QByteArray WhisperRecognizer::languageOf(WhisperStream& stream, const std::vector<float>& samples)
{
    const QByteArray wanted = stream.language.toUtf8();
    if (wanted != "auto" && whisper_lang_id(wanted.constData()) >= 0) return wanted;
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

void WhisperRecognizer::transcribe(WhisperStream& stream, SpeechSegmenter::Phrase phrase)
{
    const qint64 end = phrase.start + qint64(phrase.samples.size());
    stream.shown = end;
    stream.previewed.clear();
    const QByteArray language = languageOf(stream, phrase.samples);
    const QList<Part> parts = recognize(std::move(phrase.samples), language, Effort::Thorough);
    QString text;
    for (const Part& part : parts) text += part.text;
    sendText(stream, {cleaned(text), language, phrase.start, end});
}

// Recognizes the phrase that waits longest for it, although somebody is still saying it
void WhisperRecognizer::idle()
{
    // Leaves half of the time to others
    if (m_sincePreview.isValid() && m_sincePreview.elapsed() < m_previewDuration) return;

    std::shared_ptr<WhisperStream> next;
    std::vector<float> phrase;
    qint64 unseen = PREVIEW_STEP - 1;
    for (const auto& base : streams()) {
        const auto stream = std::static_pointer_cast<WhisperStream>(base);
        const qint64 samples = stream->segmenter.position() - stream->shown;
        // The beginning of a phrase is too short to detect its language
        const bool languageKnown = stream->language != "auto" || stream->languageAge.isValid();
        if (!stream->streaming || !languageKnown || samples <= unseen) continue;
        auto unfinished = stream->segmenter.unfinished();
        if (int(unfinished.size()) < MIN_PREVIEW) continue;
        next = stream;
        phrase = std::move(unfinished);
        unseen = samples;
    }
    if (!next) return;

    m_sincePreview.start();
    preview(*next, phrase);
    m_previewDuration = m_sincePreview.restart();
}

void WhisperRecognizer::preview(WhisperStream& stream, const std::vector<float>& phrase)
{
    stream.shown = stream.segmenter.position();
    const QByteArray language = stream.language != "auto" ? stream.language.toUtf8() : stream.detectedLanguage;
    const QList<Part> parts = recognize(phrase, language, Effort::Once);
    QString text;
    for (const Part& part : parts) text += part.text;
    text = cleaned(text);

    const int certain = commonStart(stream.previewed, text);
    stream.previewed = text;
    if (finishSentences(stream, parts, certain)) return;
    sendPreview(stream, {text, language, stream.shown - qint64(phrase.size()), stream.shown}, certain);
}

// Doesn't wait for a pause to finish what is certain. The rest stays as the next phrase
bool WhisperRecognizer::finishSentences(WhisperStream& stream, const QList<Part>& parts, int certain)
{
    for (int count = int(parts.size()) - 1; count > 0; --count) {
        QString text, rest;
        for (int i = 0; i < parts.size(); ++i) (i < count ? text : rest) += parts[i].text;
        text = cleaned(text);
        rest = cleaned(rest);
        const qint64 end = parts[count - 1].end;
        if (text.size() > certain || rest.isEmpty() || end < MIN_SENTENCE || !isSentence(text)) continue;

        const SpeechSegmenter::Phrase phrase = stream.segmenter.cut(end);
        const QByteArray language = stream.language != "auto" ? stream.language.toUtf8() : stream.detectedLanguage;
        const qint64 cut = phrase.start + qint64(phrase.samples.size());
        sendText(stream, {text, language, phrase.start, cut});
        stream.previewed = rest;
        sendPreview(stream, {rest, language, cut, stream.shown}, 0);
        return true;
    }
    return false;
}

QList<WhisperRecognizer::Part> WhisperRecognizer::recognize(std::vector<float> samples, const QByteArray& language,
                                                            Effort effort)
{
    const qint64 length = qint64(samples.size());
    // Whisper misses the last word without some silence after it, and wants at least a second
    samples.resize(std::max<size_t>(samples.size() + SAMPLE_RATE / 5, SAMPLE_RATE * 11 / 10), 0.0f);

    const bool thorough = effort == Effort::Thorough;
    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.n_threads = m_options.threads;
    params.language = language.constData();
    params.no_context = true;
    params.no_timestamps = thorough;
    params.token_timestamps = !thorough;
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

    QList<Part> parts;
    qint64 end = 0;
    whisper_context* context = m_whisper.get();
    for (int i = 0; i < whisper_full_n_segments(context); ++i) {
        if (whisper_full_get_segment_no_speech_prob(context, i) > 0.6f) continue;
        QByteArray text;
        for (int j = 0; j < whisper_full_n_tokens(context, i); ++j) {
            if (whisper_full_get_token_id(context, i, j) >= whisper_token_eot(context)) continue;
            const char* token = whisper_full_get_token_text(context, i, j);
            // A new sentence
            if (token[0] == ' ' && isSentence(QString::fromUtf8(text)))
                parts.append({QString::fromUtf8(std::exchange(text, {})), end});
            text += token;
            end = std::min<qint64>(whisper_full_get_token_data(context, i, j).t1 * SAMPLE_RATE / 100, length);
        }
        parts.append({QString::fromUtf8(text), end});
    }
    return parts;
}

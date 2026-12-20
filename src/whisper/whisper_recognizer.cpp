#include "whisper_recognizer.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <whisper.h>
#include <algorithm>
#include <cmath>

using WhisperProtocol::SAMPLE_RATE;

struct WhisperRecognizer::WhisperStream : Stream {
    std::unique_ptr<whisper_vad_context, VadDeleter> vad;
    std::vector<float> incomplete;  // Less than a window
    SpeechSegmenter segmenter;
    QByteArray detectedLanguage;  // Empty if it isn't known yet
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

bool WhisperRecognizer::load(ggml_backend_dev_t& device)
{
    whisper_context_params params = whisper_context_default_params();
    const QByteArray path = m_options.model.toUtf8();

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
        recognize(stream, noise, Effort::Once);
        recognize(stream, noise, Effort::Thorough);
    }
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
        if (!whisper_is_multilingual(m_whisper.get())) stream.language = "en";
        else if (whisper_lang_id(stream.language.toUtf8().constData()) < 0) stream.language = "auto";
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
            transcribe(stream, *phrase);
    }
    samples.erase(samples.begin(), samples.begin() + windows * WINDOW);
}

QByteArray WhisperRecognizer::languageOf(const WhisperStream& stream)
{
    return stream.language != "auto" ? stream.language.toUtf8() : stream.detectedLanguage;
}

// In the language that is spoken. Whisper can tell it from what it made of the audio to recognize it,
// so only a change takes longer
QList<WhisperRecognizer::Part> WhisperRecognizer::recognize(WhisperStream& stream, const std::vector<float>& samples,
                                                            Effort effort)
{
    const QByteArray language = languageOf(stream);
    const QList<Part> parts = recognizeIn(language.isEmpty() ? "en" : language, samples, effort);
    if (stream.language != "auto" || parts.isEmpty()) return parts;

    const float clear = samples.size() < SHORT_PHRASE ? 0.95f : 0.8f;
    const QByteArray heard = heardLanguage(language.isEmpty() ? 0 : clear);
    if (heard.isEmpty() || heard == language) return parts;
    stream.detectedLanguage = heard;
    return heard == "en" && language.isEmpty() ? parts : recognizeIn(heard, samples, effort);
}

// In the audio that was recognized last. Empty if it is less likely than the minimum
QByteArray WhisperRecognizer::heardLanguage(float minimum)
{
    whisper_context* context = m_whisper.get();
    const whisper_token start = whisper_token_sot(context);
    if (whisper_decode(context, &start, 1, 0, m_options.threads) != 0) return {};
    const float* logits = whisper_get_logits(context);
    const auto logit = [&](int language) { return logits[whisper_token_lang(context, language)]; };
    int best = 0;
    for (int language = 1; language <= whisper_lang_max_id(); ++language)
        if (logit(language) > logit(best)) best = language;
    float sum = 0;
    for (int language = 0; language <= whisper_lang_max_id(); ++language)
        sum += std::exp(logit(language) - logit(best));
    return 1 / sum >= minimum ? QByteArray(whisper_lang_str(best)) : QByteArray();
}

void WhisperRecognizer::transcribe(WhisperStream& stream, const SpeechSegmenter::Phrase& phrase)
{
    const qint64 end = phrase.start + qint64(phrase.samples.size());
    stream.shown = end;
    stream.previewed.clear();
    const QList<Part> parts = recognize(stream, phrase.samples, Effort::Thorough);
    sendText(stream, textOf(parts, languageOf(stream), phrase.start, end));
}

Recognizer::Text WhisperRecognizer::textOf(const QList<Part>& parts, const QByteArray& language, qint64 start,
                                           qint64 end) const
{
    QString text;
    for (const Part& part : parts) text += part.text;
    Text result{cleaned(text), language, start, end, {}};
    if (!tellsSpeakers()) return result;
    text.clear();
    int length = 0;
    for (const Part& part : parts) {
        text += part.text;
        const int before = std::exchange(length, int(std::min(cleaned(text).size(), result.text.size())));
        if (length > before) result.sentences.append({length - before, start + part.end});
    }
    return result;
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
        if (!stream->streaming || languageOf(*stream).isEmpty() || samples <= unseen) continue;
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
    const QList<Part> parts = recognize(stream, phrase, Effort::Once);
    const QByteArray language = languageOf(stream);
    const qint64 start = stream.shown - qint64(phrase.size());
    const Text text = textOf(parts, language, start, stream.shown);

    const int certain = commonStart(stream.previewed, text.text);
    stream.previewed = text.text;
    if (finishSentences(stream, parts, certain)) return;
    sendPreview(stream, text, certain);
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
        const QByteArray language = languageOf(stream);
        const qint64 cut = phrase.start + qint64(phrase.samples.size());
        sendText(stream, textOf(parts.first(count), language, phrase.start, cut));
        stream.previewed = rest;
        sendPreview(stream, {rest, language, cut, stream.shown, {}}, 0);
        return true;
    }
    return false;
}

QList<WhisperRecognizer::Part> WhisperRecognizer::recognizeIn(const QByteArray& language, std::vector<float> samples,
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
    params.no_timestamps = thorough && !tellsSpeakers();
    params.token_timestamps = !params.no_timestamps;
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

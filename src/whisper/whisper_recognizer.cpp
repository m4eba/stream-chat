#include "whisper_recognizer.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <whisper.h>
#include <algorithm>
#include <cmath>

using WhisperProtocol::SAMPLE_RATE;

struct WhisperRecognizer::WhisperStream : Stream {
    std::unique_ptr<whisper_vad_context, VadDeleter> vad;
    std::vector<float> incomplete;  // Less than a window
    SpeechDetection detection;
    SpeechSegmenter segmenter;
    bool streaming = true;  // Wants the text of unfinished phrases
    std::vector<float> heard;  // The last audio until the segmenter's position
    QList<QByteArray> allowed;  // Languages, if there are several to choose from. Then the stream's is "auto"
    QByteArray lastLanguage;  // If it is detected. Empty until it was clear once
    QSet<QByteArray> languages;  // All that were spoken
    qint64 reported = 0;  // Samples until the last event about the detection
    qint64 shown = 0;   // Samples whose text was sent, as a preview or finished
    QString previewed;  // The last preview of the unfinished phrase
};

namespace {

// Without descriptions of sounds that still get through, like "(applause)" or "[MUSIC]"
QString cleaned(QString text)
{
    static const QRegularExpression sounds(R"(\([^)]*\)|\[[^\]]*\]|【[^】]*】|（[^）]*）|\*[^*]*\*|♪)");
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

// Whisper takes noise for these languages: Nynorsk and Javanese
bool isNoise(const QByteArray& language)
{
    return language == "nn" || language == "jw";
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

bool WhisperRecognizer::prepare(WhisperStream& stream)
{
    if (!stream.vad) {
        auto params = whisper_vad_default_context_params();
        params.n_threads = 1;
        params.use_gpu = false;
        const QString model = QCoreApplication::applicationDirPath() + "/silero-vad.bin";
        stream.vad.reset(whisper_vad_init_from_file_with_params(model.toUtf8().constData(), params));
        if (!stream.vad) {
            fail("Can't load " + model);
            return false;
        }
        whisper_vad_reset_state(stream.vad.get());  // It starts with what was in the memory before
    }

    stream.streaming = stream.options["streaming"].toBool(true);
    stream.detection.setMode(SpeechDetection::modeOf(stream.options["detection"].toString()),
                             stream.options["ignored"].toBool());
    stream.allowed.clear();
    const QList<QByteArray> languages = stream.language.toUtf8().split(',');
    for (const QByteArray& language : languages)
        if (language != "auto" && whisper_lang_id(language.constData()) >= 0) stream.allowed.append(language);
    if (!whisper_is_multilingual(m_whisper.get())) stream.allowed = {"en"};
    stream.language = stream.allowed.size() == 1 ? QString::fromUtf8(stream.allowed.first()) : "auto";
    if (stream.allowed.size() < 2) stream.allowed.clear();
    else if (!stream.allowed.contains(stream.lastLanguage)) stream.lastLanguage.clear();
    return true;
}

void WhisperRecognizer::hear(Stream& base, const std::vector<float>& audio, qint64 skipped)
{
    auto& stream = static_cast<WhisperStream&>(base);
    if (std::exchange(stream.changed, false) && !prepare(stream)) return;
    std::vector<float>& samples = stream.incomplete;
    const bool ignored = stream.detection.ignoresModel();
    if (skipped > 0) {
        stream.segmenter.skip(skipped + qint64(samples.size()));
        samples.clear();
        stream.heard.clear();
        stream.previewed.clear();
        stream.detection.skipped();
        whisper_vad_reset_state(stream.vad.get());
    }

    constexpr int WINDOW = SpeechSegmenter::WINDOW_SIZE;
    samples.insert(samples.end(), audio.begin(), audio.end());
    const int windows = int(samples.size()) / WINDOW;
    if (windows == 0 || !whisper_vad_detect_speech_no_reset(stream.vad.get(), samples.data(), windows * WINDOW))
        return;

    if (stream.heard.size() >= 2 * KEPT_AUDIO) stream.heard.erase(stream.heard.begin(), stream.heard.end() - KEPT_AUDIO);
    stream.heard.insert(stream.heard.end(), samples.begin(), samples.begin() + windows * WINDOW);

    const float* probabilities = whisper_vad_probs(stream.vad.get());
    const int count = std::min(windows, whisper_vad_n_probs(stream.vad.get()));
    for (int i = 0; i < count && !isStopping() && !stream.closed; ++i) {
        const float* window = samples.data() + i * WINDOW;
        if (auto phrase = stream.segmenter.add(window, stream.detection.add(window, probabilities[i])))
            transcribe(stream, *phrase);
    }
    samples.erase(samples.begin(), samples.begin() + windows * WINDOW);
    if (stream.detection.wantsCheck()) check(stream);
    if (stream.detection.ignoresModel() != ignored) sendDetection(stream, !ignored);
    if (stream.segmenter.position() - stream.reported < SAMPLE_RATE) return;
    stream.reported = stream.segmenter.position();
    sendHeard(stream, stream.detection.speechShare(), stream.detection.tried(), stream.detection.understood(),
              stream.detection.isTooSlow());
}

void WhisperRecognizer::check(WhisperStream& stream)
{
    constexpr size_t LENGTH = SpeechDetection::CHECKED_WINDOWS * SpeechSegmenter::WINDOW_SIZE;
    if (stream.heard.size() < LENGTH || !stream.segmenter.unfinished().empty()) return;
    QElapsedTimer time;
    time.start();
    const std::vector<float> samples(stream.heard.end() - LENGTH, stream.heard.end());
    // Unlike recognize() it doesn't compare languages, because that takes too long to do it often
    QByteArray language = languageOf(stream);
    if (language.isEmpty()) language = stream.allowed.value(0, "en");
    Result result = recognizeIn(language, samples, Effort::Once);
    const QByteArray clear = clearLanguage();
    const bool mayBeSpoken = stream.language == "auto" && (stream.allowed.isEmpty() || stream.allowed.contains(clear));
    const bool twice = !clear.isEmpty() && clear != language && mayBeSpoken;
    if (twice) result = recognizeIn(clear, samples, Effort::Once);
    const bool understood = !clear.isEmpty() && !isUnlikely(result);
    float load = float(time.elapsed()) / 1000 * SAMPLE_RATE / float(LENGTH);
    if (!stream.allowed.isEmpty()) load *= float(stream.allowed.size()) / (twice ? 2 : 1);  // Phrases are recognized in each
    if (!isStopping()) stream.detection.checked(understood, load);
}

QByteArray WhisperRecognizer::clearLanguage()
{
    const QHash<QByteArray, float> likelihoods = heardLanguages();
    const auto likeliest = std::max_element(likelihoods.begin(), likelihoods.end());
    return *likeliest >= CLEAR_LANGUAGE && !isNoise(likeliest.key()) ? likeliest.key() : QByteArray();
}

bool WhisperRecognizer::isUnlikely(const Result& result)
{
    QString text;
    for (const Part& part : result.parts) text += part.text;
    return result.confidence < LEAST_CONFIDENCE || isNoise(result.language) || looksMadeUp(cleaned(text));
}

QByteArray WhisperRecognizer::languageOf(const WhisperStream& stream)
{
    return stream.language != "auto" ? stream.language.toUtf8() : stream.lastLanguage;
}

// In the language that is spoken. In another one Whisper would translate, and not say so.
// Tries the last language first. Whisper can tell from what it made of the audio then whether
// it may be another one, so only that takes longer
WhisperRecognizer::Result WhisperRecognizer::recognize(WhisperStream& stream, const std::vector<float>& samples,
                                                       Effort effort)
{
    if (!stream.allowed.isEmpty()) return recognizeInAll(stream, samples, effort);
    const QByteArray last = languageOf(stream);
    const Result result = recognizeIn(last.isEmpty() ? "en" : last, samples, effort);
    if (stream.language != "auto" || result.parts.isEmpty()) return result;

    const QHash<QByteArray, float> likelihoods = heardLanguages();
    const auto likeliest = [&likelihoods](const auto& languages) {
        return *std::max_element(languages.begin(), languages.end(), [&](const QByteArray& a, const QByteArray& b) {
            return likelihoods[a] < likelihoods[b];
        });
    };
    QByteArray heard = likeliest(likelihoods.keys());
    if (heard == last) return result;
    const bool isShort = samples.size() < SHORT_PHRASE;
    if (likelihoods[heard] < (isShort ? 0.95f : 0.8f)) {
        if (last.isEmpty()) return heard == result.language ? result : recognizeIn(heard, samples, effort);

        QSet<QByteArray> others = stream.languages;
        others.remove(last);
        if (!others.isEmpty()) others = {likeliest(others)};
        if (!isShort && effort == Effort::Thorough) others.insert(heard);
        // Trying again makes it look more confident, so that can't be compared
        heard = last;
        double highest = others.isEmpty() ? 0 : recognizeIn(last, samples, Effort::Once).confidence;
        for (const QByteArray& other : std::as_const(others)) {
            const double doubt = stream.languages.contains(other) ? 0 : NEW_LANGUAGE_DOUBT;
            const double confidence = recognizeIn(other, samples, Effort::Once).confidence - doubt;
            if (confidence <= highest) continue;
            highest = confidence;
            heard = other;
        }
        if (heard == last) return result;
    }
    stream.languages.insert(heard);
    stream.lastLanguage = heard;
    return heard == result.language ? result : recognizeIn(heard, samples, effort);
}

WhisperRecognizer::Result WhisperRecognizer::recognizeInAll(WhisperStream& stream, const std::vector<float>& samples,
                                                            Effort effort)
{
    // Previews only try another one if it is clear
    const bool all = effort == Effort::Thorough || stream.lastLanguage.isEmpty();
    QList<QByteArray> languages = stream.allowed;
    if (!stream.lastLanguage.isEmpty()) languages.move(languages.indexOf(stream.lastLanguage), 0);

    Result best;
    double highest = 0;
    QHash<QByteArray, float> likelihoods;
    float sum = 0;
    for (const QByteArray& language : std::as_const(languages)) {
        if (!all && !likelihoods.isEmpty() && likelihoods[language] < 0.8f * sum) continue;
        // Trying again makes it look more confident, so that can't be compared
        const Result result = recognizeIn(language, samples, Effort::Once);
        if (likelihoods.isEmpty()) {
            likelihoods = heardLanguages();
            for (const QByteArray& other : std::as_const(languages)) sum += likelihoods[other];
        }
        const double likelihood = std::clamp(likelihoods[language] / std::max(sum, 1e-6f), 0.001f, 0.999f);
        const double doubt = isUnlikely(result) ? 1 : 0;  // Repeated text looks confident
        const double score = result.confidence + LANGUAGE_WEIGHT * std::log(likelihood) - doubt;
        if (!best.parts.isEmpty() && score <= highest) continue;
        highest = score;
        best = result;
    }
    if (best.parts.isEmpty()) return best;
    if (all) stream.lastLanguage = best.language;
    return effort == Effort::Thorough && isUnlikely(best) ? recognizeIn(best.language, samples, effort) : best;
}

QHash<QByteArray, float> WhisperRecognizer::heardLanguages()
{
    whisper_context* context = m_whisper.get();
    // It only remembers the last part, which can be very short
    if (m_windows > 1 && whisper_encode(context, 0, m_options.threads) != 0) return {{"en", 0.0f}};
    const whisper_token start = whisper_token_sot(context);
    if (whisper_decode(context, &start, 1, 0, m_options.threads) != 0) return {{"en", 0.0f}};
    const float* logits = whisper_get_logits(context);
    const int count = whisper_lang_max_id() + 1;
    float highest = logits[whisper_token_lang(context, 0)], sum = 0;
    for (int i = 1; i < count; ++i) highest = std::max(highest, logits[whisper_token_lang(context, i)]);
    for (int i = 0; i < count; ++i) sum += std::exp(logits[whisper_token_lang(context, i)] - highest);
    QHash<QByteArray, float> result;
    for (int i = 0; i < count; ++i)
        result.insert(whisper_lang_str(i), std::exp(logits[whisper_token_lang(context, i)] - highest) / sum);
    return result;
}

void WhisperRecognizer::transcribe(WhisperStream& stream, const SpeechSegmenter::Phrase& phrase)
{
    const qint64 end = phrase.start + qint64(phrase.samples.size());
    stream.shown = end;
    stream.previewed.clear();
    const Result result = recognize(stream, phrase.samples, Effort::Thorough);
    if (stream.detection.ignoresModel() && !isStopping()) {
        const bool unlikely = isUnlikely(result);
        if (stream.detection.wantsResults()) stream.detection.recognized(!unlikely && !clearLanguage().isEmpty());
        if (unlikely) return;
    }
    sendText(stream, textOf(result.parts, result.language, phrase.start, end));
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

bool WhisperRecognizer::translateNext()
{
    const Translation next = nextTranslation();
    if (!next.stream) return false;
    const auto& stream = static_cast<const WhisperStream&>(*next.stream);
    const qint64 first = stream.segmenter.position() - qint64(stream.heard.size());
    const qint64 start = next.start - first;
    const qint64 end = std::min(next.end - first, qint64(stream.heard.size()));
    QString text;
    if (start >= 0 && start < end && whisper_lang_id(next.language.constData()) >= 0) {
        const Result result = recognizeIn(next.language, {stream.heard.begin() + start, stream.heard.begin() + end},
                                          Effort::Thorough, Task::Translate);
        for (const Part& part : result.parts) text += part.text;
    }
    sendTranslation(next, cleaned(text));
    return true;
}

// Recognizes the phrase that waits longest for it, although somebody is still saying it
void WhisperRecognizer::idle()
{
    if (translateNext()) return;
    // Leaves half of the time to others
    if (m_sincePreview.isValid() && m_sincePreview.elapsed() < m_previewDuration) return;

    std::shared_ptr<WhisperStream> next;
    std::vector<float> phrase;
    qint64 unseen = PREVIEW_STEP - 1;
    for (const auto& base : streams()) {
        const auto stream = std::static_pointer_cast<WhisperStream>(base);
        const qint64 samples = stream->segmenter.position() - stream->shown;
        // Too uncertain without detected speech
        if (!stream->streaming || stream->detection.ignoresModel()) continue;
        // The beginning of a phrase is too short to detect its language
        if (languageOf(*stream).isEmpty() || samples <= unseen) continue;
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
    const Result result = recognize(stream, phrase, Effort::Once);
    const qint64 start = stream.shown - qint64(phrase.size());
    const Text text = textOf(result.parts, result.language, start, stream.shown);

    const int certain = commonStart(stream.previewed, text.text);
    stream.previewed = text.text;
    if (finishSentences(stream, result, certain)) return;
    sendPreview(stream, text, certain);
}

// Doesn't wait for a pause to finish what is certain. The rest stays as the next phrase
bool WhisperRecognizer::finishSentences(WhisperStream& stream, const Result& result, int certain)
{
    const QList<Part>& parts = result.parts;
    for (int count = int(parts.size()) - 1; count > 0; --count) {
        QString text, rest;
        for (int i = 0; i < parts.size(); ++i) (i < count ? text : rest) += parts[i].text;
        text = cleaned(text);
        rest = cleaned(rest);
        const qint64 end = parts[count - 1].end;
        if (text.size() > certain || rest.isEmpty() || end < MIN_SENTENCE || !isSentence(text)) continue;

        const SpeechSegmenter::Phrase phrase = stream.segmenter.cut(end);
        const qint64 cut = phrase.start + qint64(phrase.samples.size());
        sendText(stream, textOf(parts.first(count), result.language, phrase.start, cut));
        stream.previewed = rest;
        sendPreview(stream, {rest, result.language, cut, stream.shown, {}}, 0);
        return true;
    }
    return false;
}

WhisperRecognizer::Result WhisperRecognizer::recognizeIn(const QByteArray& language, std::vector<float> samples,
                                                         Effort effort, Task task)
{
    const qint64 length = qint64(samples.size());
    // Whisper misses the last word without some silence after it, and wants at least a second
    samples.resize(std::max<size_t>(samples.size() + SAMPLE_RATE / 5, SAMPLE_RATE * 11 / 10), 0.0f);

    const bool thorough = effort == Effort::Thorough;
    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.n_threads = m_options.threads;
    params.language = language.constData();
    params.no_context = true;
    params.translate = task == Task::Translate;
    params.no_timestamps = thorough && (params.translate || !tellsSpeakers());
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
    m_windows = 0;
    params.encoder_begin_callback = [](whisper_context*, whisper_state*, void* windows) {
        ++*static_cast<int*>(windows);
        return true;
    };
    params.encoder_begin_callback_user_data = &m_windows;
    if (whisper_full(m_whisper.get(), params, samples.data(), int(samples.size())) != 0) return {};

    Result result;
    result.language = language;
    double confidence = 0;
    int tokens = 0;
    qint64 end = 0;
    whisper_context* context = m_whisper.get();
    for (int i = 0; i < whisper_full_n_segments(context); ++i) {
        if (whisper_full_get_segment_no_speech_prob(context, i) > 0.6f) continue;
        QByteArray text;
        for (int j = 0; j < whisper_full_n_tokens(context, i); ++j) {
            const whisper_token id = whisper_full_get_token_id(context, i, j);
            if (id <= whisper_token_eot(context)) {  // The others are times
                confidence += whisper_full_get_token_data(context, i, j).plog;
                ++tokens;
            }
            if (id >= whisper_token_eot(context)) continue;
            const char* token = whisper_full_get_token_text(context, i, j);
            // A new sentence
            if (token[0] == ' ' && isSentence(QString::fromUtf8(text)))
                result.parts.append({QString::fromUtf8(std::exchange(text, {})), end});
            text += token;
            end = std::min<qint64>(whisper_full_get_token_data(context, i, j).t1 * SAMPLE_RATE / 100, length);
        }
        result.parts.append({QString::fromUtf8(text), end});
    }
    if (tokens > 0) result.confidence = confidence / tokens;
    return result;
}

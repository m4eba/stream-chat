#include "nemotron_recognizer.h"
#include <QJsonArray>
#include <QLocale>
#include <parakeet_capi.h>
#include <algorithm>
#include <utility>

using WhisperProtocol::SAMPLE_RATE;

namespace pk {
void set_num_threads(int count);  // Not in its C interface
}

struct NemotronRecognizer::NemotronStream : Stream {
    std::unique_ptr<parakeet_stream, SessionDeleter> session;
    qint64 sessionStart = 0;  // Samples since the beginning of the stream
    qint64 position = 0;
    StreamedPhrase phrase;
};

void NemotronRecognizer::ContextDeleter::operator()(parakeet_ctx* context) const { parakeet_capi_free(context); }
void NemotronRecognizer::SessionDeleter::operator()(parakeet_stream* session) const
{
    parakeet_capi_stream_free(session);
}

NemotronRecognizer::NemotronRecognizer(const Options& options, EventHandler onEvent)
    : Recognizer(options, std::move(onEvent))
{
    if (!m_options.gpu) qputenv("PARAKEET_DEVICE", "cpu");
    pk::set_num_threads(m_options.threads);
    startThread();
}

NemotronRecognizer::~NemotronRecognizer()
{
    stopThread();
}

bool NemotronRecognizer::load(ggml_backend_dev_t&)
{
    m_context.reset(parakeet_capi_load(m_options.model.toUtf8().constData()));
    if (!m_context) {
        fail("Can't load the speech model: " + QString::fromUtf8(parakeet_capi_load_error()));
        return false;
    }

    // The first use takes seconds on a GPU, which is better done before there is audio
    const auto session = beginSession("auto");
    const std::vector<float> silence(2 * SAMPLE_RATE, 0.0f);
    char* json = session ? parakeet_capi_stream_feed_json(session.get(), silence.data(), int(silence.size())) : nullptr;
    if (!json) {
        fail("Can't use the speech model: " + QString::fromUtf8(parakeet_capi_last_error(m_context.get())));
        return false;
    }
    parakeet_capi_free_string(json);
    return true;
}

std::shared_ptr<Recognizer::Stream> NemotronRecognizer::createStream() const
{
    return std::make_shared<NemotronStream>();
}

std::unique_ptr<parakeet_stream, NemotronRecognizer::SessionDeleter>
NemotronRecognizer::beginSession(const QString& language) const
{
    // Some languages are only known with their country
    const QString country = QLocale(language).name().replace('_', '-');
    for (const QString& name : {language, country, QString("auto")})
        if (auto* session = parakeet_capi_stream_begin_lang(m_context.get(), name.toUtf8().constData()))
            return std::unique_ptr<parakeet_stream, SessionDeleter>(session);
    return nullptr;
}

void NemotronRecognizer::restart(NemotronStream& stream)
{
    if (stream.session) {
        add(stream, parakeet_capi_stream_finalize_json(stream.session.get()));
        sendText(stream, textOf(stream, stream.phrase.current()));
    }
    stream.phrase = {};
    stream.session = beginSession(stream.language);
    stream.sessionStart = stream.position;
}

void NemotronRecognizer::hear(Stream& base, const std::vector<float>& audio, qint64 skipped)
{
    auto& stream = static_cast<NemotronStream&>(base);
    const bool silent = stream.phrase.current().text.isEmpty();
    if (stream.changed && stream.language.contains(',')) stream.language = "auto";
    if (std::exchange(stream.changed, false) || !stream.session || skipped > 0
        || (silent && stream.position - stream.sessionStart > MAX_SESSION)) {
        stream.position += skipped;
        restart(stream);
        if (!stream.session)
            return fail("Can't use the speech model: " + QString::fromUtf8(parakeet_capi_last_error(m_context.get())));
    }

    for (size_t i = 0; i < audio.size() && !isStopping() && !stream.closed; i += STEP) {
        const int count = int(std::min<size_t>(STEP, audio.size() - i));
        stream.position += count;
        add(stream, parakeet_capi_stream_feed_json(stream.session.get(), audio.data() + i, count));
    }
}

Recognizer::Text NemotronRecognizer::textOf(const NemotronStream& stream, const StreamedPhrase::Phrase& phrase)
{
    const QByteArray language = stream.language == "auto" ? phrase.language : stream.language.toUtf8();
    const auto sample = [&stream](double seconds) { return stream.sessionStart + qint64(seconds * SAMPLE_RATE); };
    Text text{phrase.text, language, sample(phrase.start), sample(phrase.end), {}};
    for (const auto& sentence : phrase.sentences) text.sentences.append({sentence.length, sample(sentence.end)});
    return text;
}

void NemotronRecognizer::add(NemotronStream& stream, char* json)
{
    if (!json) return fail("The speech model failed: " + QString::fromUtf8(parakeet_capi_last_error(m_context.get())));
    const QJsonObject result = QJsonDocument::fromJson(json).object();
    parakeet_capi_free_string(json);

    QList<StreamedPhrase::Word> words;
    const QJsonArray array = result["words"].toArray();
    for (const QJsonValue& word : array) {
        const QString text = word["w"].toString();
        if (text.isEmpty() || text.startsWith('<')) continue;  // Marks the language
        words.append({word["start"].toDouble(), word["end"].toDouble()});
    }

    const double position = double(stream.position - stream.sessionStart) / SAMPLE_RATE;
    const QString text = result["text"].toString();
    const auto phrases = stream.phrase.add(text, words, position);
    for (const auto& phrase : phrases) sendText(stream, textOf(stream, phrase));
    if (text.isEmpty()) return;
    const StreamedPhrase::Phrase current = stream.phrase.current();
    sendPreview(stream, textOf(stream, current), int(current.text.size()));
}

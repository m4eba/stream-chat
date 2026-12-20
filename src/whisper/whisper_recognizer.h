#ifndef WHISPER_RECOGNIZER_H
#define WHISPER_RECOGNIZER_H

#include <QElapsedTimer>
#include "recognizer.h"
#include "speech_segmenter.h"

struct whisper_context;
struct whisper_vad_context;

/**
 * Whisper only understands whole recordings. To stream, it recognizes the phrase
 * that somebody is saying again and again while it grows: what stays the same is
 * certain, and certain sentences are finished without waiting for a pause.
 */
class WhisperRecognizer final : public Recognizer {
public:
    WhisperRecognizer(const Options& options, EventHandler onEvent);
    ~WhisperRecognizer() override;

private:
    struct WhisperStream;
    struct WhisperDeleter { void operator()(whisper_context* context) const; };
    struct VadDeleter { void operator()(whisper_vad_context* context) const; };
    enum class Effort {
        Once,     // For previews, with the times of the sentences
        Thorough  // Tries again if the result is doubtful
    };
    // A part of the recognized text, usually a sentence
    struct Part {
        QString text;
        qint64 end = 0;  // Samples
    };

    bool load(ggml_backend_dev_t& device) override;
    std::shared_ptr<Stream> createStream() const override;
    void hear(Stream& stream, const std::vector<float>& audio, qint64 skipped) override;
    void idle() override;

    void transcribe(WhisperStream& stream, const SpeechSegmenter::Phrase& phrase);
    void preview(WhisperStream& stream, const std::vector<float>& phrase);
    bool finishSentences(WhisperStream& stream, const QList<Part>& parts, int certain);
    // Start: of the audio with the parts
    Text textOf(const QList<Part>& parts, const QByteArray& language, qint64 start, qint64 end) const;
    static QByteArray languageOf(const WhisperStream& stream);
    QList<Part> recognize(WhisperStream& stream, const std::vector<float>& samples, Effort effort);
    QList<Part> recognizeIn(const QByteArray& language, std::vector<float> samples, Effort effort);
    QByteArray heardLanguage(float minimum);

    // Whisper looks at 1500 frames (30 seconds) by default, which takes twice as long.
    // This is still twice as much as the longest phrase
    static constexpr int AUDIO_CONTEXT = 768;
    // New audio that is worth another preview, and the least that Whisper understands
    static constexpr int PREVIEW_STEP = WhisperProtocol::SAMPLE_RATE * 4 / 10;
    static constexpr int MIN_PREVIEW = WhisperProtocol::SAMPLE_RATE;
    static constexpr int MIN_SENTENCE = WhisperProtocol::SAMPLE_RATE * 3 / 2;
    // Other languages are often heard in less than this
    static constexpr size_t SHORT_PHRASE = WhisperProtocol::SAMPLE_RATE * 2;

    std::unique_ptr<whisper_context, WhisperDeleter> m_whisper;
    QElapsedTimer m_sincePreview;
    qint64 m_previewDuration = 0;
};

#endif // WHISPER_RECOGNIZER_H

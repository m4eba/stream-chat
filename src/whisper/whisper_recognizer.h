#ifndef WHISPER_RECOGNIZER_H
#define WHISPER_RECOGNIZER_H

#include <QElapsedTimer>
#include "recognizer.h"
#include "speech_detection.h"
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
    enum class Task {
        Transcribe,
        Translate  // To English
    };
    // A part of the recognized text, usually a sentence
    struct Part {
        QString text;
        qint64 end = 0;  // Samples
    };
    struct Result {
        QList<Part> parts;
        QByteArray language;
        double confidence = -100;  // Average of the tokens' logarithmic probabilities
    };

    bool load(ggml_backend_dev_t& device) override;
    std::shared_ptr<Stream> createStream() const override;
    void hear(Stream& stream, const std::vector<float>& audio, qint64 skipped) override;
    void idle() override;

    bool prepare(WhisperStream& stream);  // For its options. False if that isn't possible
    void check(WhisperStream& stream);  // Whether there is speech that the voice detection misses
    void transcribe(WhisperStream& stream, const SpeechSegmenter::Phrase& phrase);
    void preview(WhisperStream& stream, const std::vector<float>& phrase);
    bool translateNext();  // False if there is nothing to translate
    bool finishSentences(WhisperStream& stream, const Result& result, int certain);
    // Start: of the audio with the parts
    Text textOf(const QList<Part>& parts, const QByteArray& language, qint64 start, qint64 end) const;
    static QByteArray languageOf(const WhisperStream& stream);
    Result recognize(WhisperStream& stream, const std::vector<float>& samples, Effort effort);
    Result recognizeIn(const QByteArray& language, std::vector<float> samples, Effort effort,
                       Task task = Task::Transcribe);
    // Compares what it makes of the audio in each of the stream's languages
    Result recognizeInAll(WhisperStream& stream, const std::vector<float>& samples, Effort effort);
    bool isUnderstood(const Result& result);  // Speech, not noise or music. Call it right after recognizing
    QByteArray clearLanguage();  // Of the audio that was recognized last. Empty in noise and music
    static bool isUnlikely(const Result& result);
    QHash<QByteArray, float> heardLanguages();  // How likely each one is in the audio that was recognized last

    // Whisper looks at 1500 frames (30 seconds) by default, which takes twice as long.
    // This is still twice as much as the longest phrase
    static constexpr int AUDIO_CONTEXT = 768;
    // That can still be translated
    static constexpr size_t KEPT_AUDIO = WhisperProtocol::SAMPLE_RATE * 60;
    // New audio that is worth another preview, and the least that Whisper understands
    static constexpr int PREVIEW_STEP = WhisperProtocol::SAMPLE_RATE * 4 / 10;
    static constexpr int MIN_PREVIEW = WhisperProtocol::SAMPLE_RATE;
    static constexpr int MIN_SENTENCE = WhisperProtocol::SAMPLE_RATE * 3 / 2;
    // Other languages are often heard in less than this
    static constexpr size_t SHORT_PHRASE = WhisperProtocol::SAMPLE_RATE * 2;
    // How much more confident Whisper must be in a language that wasn't spoken in the stream before
    static constexpr double NEW_LANGUAGE_DOUBT = 0.6;

    // Speech has a clear language. In music and noise Whisper guesses
    static constexpr float CLEAR_LANGUAGE = 0.6f;
    static constexpr double LEAST_CONFIDENCE = -1;
    // How much the likelihood of a language counts, compared to the confidence in its text
    static constexpr double LANGUAGE_WEIGHT = 0.3;

    std::unique_ptr<whisper_context, WhisperDeleter> m_whisper;
    int m_windows = 0;  // In how many parts it looked at the audio
    QElapsedTimer m_sincePreview;
    qint64 m_previewDuration = 0;
};

#endif // WHISPER_RECOGNIZER_H

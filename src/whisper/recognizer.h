#ifndef RECOGNIZER_H
#define RECOGNIZER_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "speech_segmenter.h"
#include "whisper_protocol.h"

struct whisper_context;
struct whisper_vad_context;

/**
 * Turns the audio of any number of streams into text, in its own thread.
 * All streams share one model and take turns.
 */
class Recognizer {
public:
    struct Options {
        QString model;
        QString vadModel;  // Detects speech
        bool gpu = true;
        int threads = 4;
    };
    // Called from the recognizer's thread with events as in whisper_protocol.h
    using EventHandler = std::function<void(const QJsonObject&)>;

    Recognizer(const Options& options, EventHandler onEvent);
    ~Recognizer();

    void open(quint32 stream, const QString& language);
    void close(quint32 stream);
    void addAudio(quint32 stream, const QByteArray& samples);

private:
    struct Stream;
    struct WhisperDeleter { void operator()(whisper_context* context) const; };
    struct VadDeleter { void operator()(whisper_vad_context* context) const; };

    void run();
    bool load();
    std::shared_ptr<Stream> nextStream(std::vector<float>& audio, qint64& skipped);
    bool hear(Stream& stream, const std::vector<float>& audio, qint64 skipped);
    void process(Stream& stream, const std::vector<float>& audio);
    void transcribe(Stream& stream, SpeechSegmenter::Phrase phrase);
    void preview();
    QString recognize(std::vector<float> samples, const QByteArray& language, bool thorough);
    QByteArray languageOf(Stream& stream, const std::vector<float>& samples);

    // Recognizing can't keep up with more than this waiting, so older audio is skipped
    static constexpr int MAX_WAITING_SECONDS = 15;
    static constexpr int KEPT_SECONDS = 3;
    // Whisper looks at 1500 frames (30 seconds) by default, which takes twice as long.
    // This is still twice as much as the longest phrase
    static constexpr int AUDIO_CONTEXT = 768;
    // New audio that is worth another preview, and the least that Whisper understands
    static constexpr int PREVIEW_STEP = WhisperProtocol::SAMPLE_RATE * 4 / 10;
    static constexpr int MIN_PREVIEW = WhisperProtocol::SAMPLE_RATE;

    const Options m_options;
    const EventHandler m_onEvent;
    std::unique_ptr<whisper_context, WhisperDeleter> m_whisper;

    std::mutex m_mutex;  // For m_streams and the streams' waiting audio
    std::condition_variable m_audioArrived;
    QHash<quint32, std::shared_ptr<Stream>> m_streams;
    quint32 m_lastStream = 0;

    // Only used by the recognizer's thread
    QElapsedTimer m_sincePreview;
    qint64 m_previewDuration = 0;

    std::atomic<bool> m_stopping{false};
    std::thread m_thread;
};

#endif // RECOGNIZER_H

#ifndef RECOGNIZER_H
#define RECOGNIZER_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>
#include "local_models/model_server_main.h"
#include "speaker_tracker.h"
#include "whisper_protocol.h"

/**
 * Turns the audio of any number of streams into text, in its own thread.
 * All streams share one model and take turns.
 */
class Recognizer : public ModelEngine {
public:
    // The one for this kind of model file
    static std::unique_ptr<ModelEngine> create(const Options& options, EventHandler onEvent);

    void handle(const Frames::Frame& frame) override;
    Work work() override;

protected:
    struct Stream {
        virtual ~Stream() = default;

        quint32 id = 0;
        QJsonObject options;  // Of the "open" command
        QString language;  // Code, "auto", or several codes with commas between them
        bool changed = true;  // The options, since the last audio

        std::optional<QJsonObject> newOptions;  // Guarded by the recognizer's mutex

        std::vector<float> waiting;  // Guarded by the recognizer's mutex
        std::atomic<bool> closed{false};
        SpeakerTracker::Session speakers;
    };
    // Of something that was said in a stream
    struct Translation {
        std::shared_ptr<Stream> stream;  // Null if there is none
        QString id;
        QByteArray language;  // Code of the spoken one
        qint64 start = 0;     // Samples since the beginning of the stream
        qint64 end = 0;
    };
    struct Sentence {
        int length = 0;  // Characters in the text
        qint64 end = 0;  // Samples since the beginning of the stream
    };
    struct Text {
        QString text;
        QByteArray language;  // Code
        qint64 start = 0;     // Samples since the beginning of the stream
        qint64 end = 0;
        QList<Sentence> sentences;  // Empty if their times aren't known
    };

    Recognizer(const Options& options, EventHandler onEvent);

    // Call these in the constructor and destructor of the final class
    void startThread();
    void stopThread();

    // The rest runs in the recognizer's thread
    // Device: the GPU to use, or null. Sets it to null if only the CPU works
    virtual bool load(ggml_backend_dev_t& device) = 0;
    virtual std::shared_ptr<Stream> createStream() const = 0;
    // Skipped: how many samples were left out before the audio
    virtual void hear(Stream& stream, const std::vector<float>& audio, qint64 skipped) = 0;
    virtual void idle() {}  // No audio is waiting

    QList<std::shared_ptr<Stream>> streams();
    Translation nextTranslation();  // That the app asked for
    bool isStopping() const { return m_stopping; }
    bool tellsSpeakers() const { return m_speakers != nullptr; }  // Needs the times of the sentences
    void fail(const QString& error);
    void sendText(const Stream& stream, const Text& text);
    void sendPreview(const Stream& stream, const Text& text, int certain);
    void sendDetection(const Stream& stream, bool ignored);
    void sendHeard(const Stream& stream, std::optional<float> speech, int tried, int understood, bool slow);
    void sendTranslation(const Translation& translation, const QString& text);

    const Options m_options;
    const EventHandler m_onEvent;
    std::atomic<bool> m_stopping{false};

private:
    void run();
    std::shared_ptr<Stream> nextStream(std::vector<float>& audio, qint64& skipped);
    void open(quint32 id, const QJsonObject& options);
    void close(quint32 id);
    void addAudio(quint32 id, const QByteArray& samples);
    void addTranslation(const QJsonObject& message);
    void trackSpeakers(Stream& stream, const std::vector<float>& audio, qint64 skipped);

    // Recognizing can't keep up with more than this waiting, so older audio is skipped
    static constexpr int MAX_WAITING_SECONDS = 15;
    static constexpr int KEPT_SECONDS = 3;
    static constexpr int MIN_AUDIO = 512;

    std::unique_ptr<SpeakerTracker> m_speakers;  // Null if it isn't wanted or possible
    std::mutex m_mutex;  // For m_streams, the streams' waiting audio and m_translations
    std::condition_variable m_audioArrived;
    QHash<quint32, std::shared_ptr<Stream>> m_streams;
    quint32 m_lastStream = 0;
    QList<Translation> m_translations;
    std::thread m_thread;
    WorkTime m_workTime;
    std::atomic<qint64> m_heard{0};  // Samples
};

#endif // RECOGNIZER_H

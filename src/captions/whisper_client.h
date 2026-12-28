#ifndef WHISPER_CLIENT_H
#define WHISPER_CLIENT_H

#include <QHash>
#include <QObject>
#include "local_models/model_server.h"
#include "speaker_turns.h"

/**
 * Talks to the speech recognition server (src/whisper), which runs while there
 * are streams. The protocol is in whisper/whisper_protocol.h.
 */
class WhisperClient : public QObject {
    Q_OBJECT

public:
    static inline const QString MODEL_MISSING =
        "The speech model isn't downloaded. Download it or choose another one in Settings → Captions & Translation";

    struct Options {
        QString language = "auto";   // See whisper_protocol.h
        QString detection = "auto";
        bool ignored = false;
    };

    // How the voice detection of a stream is doing. Only Whisper models use it
    struct Detection {
        ModelStats::Series speech;  // Which share of the last 30 s it heard
        int tried = 0;       // Phrases that Whisper got to find out whether that is right
        int understood = 0;  // Those with speech
        bool slow = false;   // Too slow to recognize everything instead
    };

    explicit WhisperClient(QObject* parent = nullptr);

    void open(quint32 stream, const Options& options);
    void change(quint32 stream, const Options& options);
    void close(quint32 stream);
    // 16 kHz mono 16 bit. Returns how many samples were sent before, or -1 if the server can't take them now
    qint64 addAudio(quint32 stream, const QByteArray& samples);

    Detection detection(quint32 stream) const { return m_streams.value(stream).detection; }
    Options options(quint32 stream) const { return m_streams.value(stream).options; }

    // To English. Only with models that can do that
    void translate(quint32 stream, const QString& id, const RecognizedText& text);

    // Why there is no text at the moment, empty if everything works
    QString status() const { return m_server.status(); }
    ModelServer& server() { return m_server; }

signals:
    void statusChanged();
    // Unfinished ones come again until they are finished. Their speakers aren't known yet
    void textRecognized(quint32 stream, const RecognizedText& text);
    void speakersHeard(quint32 stream, const QList<SpeakerTurns::Turn>& turns, qint64 until);
    void translated(quint32 stream, const QString& id, const QString& translation);  // Empty if it failed
    void detectionChanged(quint32 stream, bool ignored);  // Found out itself
    void audioSkipped(quint32 stream);  // The computer is too slow

private:
    struct Stream {
        Options options;
        qint64 sent = 0;  // Samples
        // When which samples were sent: their count, ModelStats::now()
        QList<QPair<qint64, qint64>> times;
        qint64 shown = 0;  // Milliseconds of its audio whose words arrived
        QStringList translating;
        Detection detection;
    };

    void onEvent(const QJsonObject& event);
    void sendOpen(quint32 stream);
    void sendOptions(quint32 stream);
    void dropTranslations();
    void measure(Stream& stream, const QJsonObject& event);

    static constexpr qint64 MAX_UNSENT = 4 * 1024 * 1024;
    static constexpr qint64 TIMES_KEPT = 60 * 1000;

    ModelServer m_server;
    QHash<quint32, Stream> m_streams;
};

#endif // WHISPER_CLIENT_H

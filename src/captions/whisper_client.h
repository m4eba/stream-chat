#ifndef WHISPER_CLIENT_H
#define WHISPER_CLIENT_H

#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>

/**
 * Runs the speech recognition server (src/whisper) while there are streams,
 * and talks to it. The protocol is in whisper/whisper_protocol.h.
 */
class WhisperClient : public QObject {
    Q_OBJECT

public:
    explicit WhisperClient(QObject* parent = nullptr);
    ~WhisperClient() override;

    void open(quint32 stream);
    void close(quint32 stream);
    // 16 kHz mono 16 bit. Returns how many samples were sent before, or -1 if the server can't take them now
    qint64 addAudio(quint32 stream, const QByteArray& samples);

    // Why there is no text at the moment, empty if everything works
    QString status() const { return m_status; }

signals:
    void statusChanged();
    // start: its place in the sent audio, age: how long ago it was sent, in milliseconds
    void textRecognized(quint32 stream, const QString& text, const QString& language, qint64 start, int age);
    // The phrase somebody is still saying. May change until textRecognized
    void textPreviewed(quint32 stream, const QString& text, qint64 start);
    void audioSkipped(quint32 stream);  // The computer is too slow

private:
    struct Config {
        QString model;
        QString language;
        bool gpu = true;

        bool operator==(const Config& other) const
        {
            return model == other.model && language == other.language && gpu == other.gpu;
        }
    };

    static Config currentConfig();
    static QString serverProgram();

    void start();
    void stop();
    void onServerOutput();
    void onServerFinished();
    void onFramesArrived();
    void sendOpen(quint32 stream);
    void retryLater(const QString& status);
    void setStatus(const QString& status);

    static constexpr int IDLE_TIME = 60 * 1000;
    static constexpr int RETRY_DELAY = 10 * 1000;
    static constexpr qint64 MAX_UNSENT = 4 * 1024 * 1024;

    QProcess* m_process = nullptr;
    QLocalSocket* m_socket = nullptr;
    QString m_socketName;
    QString m_serverError;
    Config m_config;
    QHash<quint32, qint64> m_streams;  // Samples that were sent
    QTimer m_idleTimer;   // Stops the server some time after the last stream
    QTimer m_retryTimer;
    QString m_status;
    bool m_ready = false;
    bool m_gpuFailed = false;  // Until the settings change
};

#endif // WHISPER_CLIENT_H

#ifndef MODEL_SERVER_H
#define MODEL_SERVER_H

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <functional>
#include "model_stats.h"

/**
 * Runs a server for a model (see model_server_main.h) while it is needed,
 * and receives its events. Starts it again if it fails, without the GPU if that
 * may be the reason.
 */
class ModelServer : public QObject {
    Q_OBJECT

public:
    struct Config {
        QString model;    // File, or the service's name for it
        QString options;  // Anything else that needs a restart when it changes
        bool gpu = true;
        QString service;  // Empty for models on this computer
        QString apiKey;
        QString speakerModel;  // For speech recognition, empty if speakers don't need to be told apart

        bool operator==(const Config& other) const
        {
            return model == other.model && options == other.options && gpu == other.gpu
                && service == other.service && apiKey == other.apiKey
                && speakerModel == other.speakerModel;
        }
    };
    struct Kind {
        QString program;
        const char* variable;  // Environment variable that selects another program
        QString purpose;       // For example "speech recognition"
        QString modelMissing;  // Tells what to do
        std::function<Config()> config;  // From the settings
    };

    explicit ModelServer(const Kind& kind, QObject* parent = nullptr);
    ~ModelServer() override;

    // Starts it, or stops it some time later
    void setNeeded(bool needed);

    bool isReady() const { return m_ready; }
    bool isStarting() const { return m_process && !m_ready; }
    QLocalSocket* socket() const { return m_socket; }
    // Why it isn't ready, empty if it is or isn't needed
    QString status() const { return m_status; }
    const Config& config() const { return m_config; }
    Config nextConfig() const { return m_kind.config(); }  // The one in the settings
    ModelStats& stats() { return m_stats; }                // Since it was last started
    qint64 processId() const { return m_process ? m_process->processId() : 0; }
    int crashes() const { return m_crashes; }              // How often it quit on its own

signals:
    void ready();
    void stopped();  // Everything that it was doing is lost
    void failed(const QString& error);  // It tries again later
    void statusChanged();
    void eventReceived(const QJsonObject& event);

private:
    QString program() const;
    void start();
    void stop();
    void applySettings();
    void onOutput();
    void onFinished();
    void onFramesArrived();
    void retryLater(const QString& error);
    void setStatus(const QString& status);

    static constexpr int IDLE_TIME = 60 * 1000;
    static constexpr int RETRY_DELAY = 10 * 1000;

    const Kind m_kind;
    Config m_config;
    ModelStats m_stats;
    int m_crashes = 0;
    QProcess* m_process = nullptr;
    QLocalSocket* m_socket = nullptr;
    QString m_socketName;
    QString m_error;
    QTimer m_idleTimer;
    QTimer m_retryTimer;
    QString m_status;
    bool m_needed = false;
    bool m_ready = false;
    bool m_gpuFailed = false;  // Until the settings change
};

#endif // MODEL_SERVER_H

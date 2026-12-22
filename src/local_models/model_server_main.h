#ifndef MODEL_SERVER_MAIN_H
#define MODEL_SERVER_MAIN_H

#include <QElapsedTimer>
#include <QJsonObject>
#include <QString>
#include <functional>
#include <memory>
#include <mutex>
#include "frames.h"
#ifdef HAVE_LOCAL_MODELS
#include <ggml-backend.h>
#endif

// The work of a server. Loads a local model in a thread of its own
class ModelEngine {
public:
    struct Options {
        QString model;    // File, or the service's name for it
        QString service;  // Empty for models on this computer
        QString apiKey;
        QString speakerModel;  // File, empty if speakers don't need to be told apart
        bool gpu = true;
        int threads = 4;
    };
    // Can be called from any thread, with events as in frames.h and the server's protocol
    using EventHandler = std::function<void(const QJsonObject& event)>;
    using Factory = std::function<std::unique_ptr<ModelEngine>(const Options& options, EventHandler onEvent)>;

    virtual ~ModelEngine() = default;
    virtual void handle(const Frames::Frame& frame) = 0;

    // Since it was started, for the "stats" event. Can be called from any thread
    struct Work {
        qint64 busy = 0;
        qint64 done = 0;
        qint64 waiting = 0;
    };
    virtual Work work() = 0;

#ifdef HAVE_LOCAL_MODELS
    static ggml_backend_dev_t gpu();  // Null if there is none
    static void logProblems(ggml_log_level level, const char* text, void*);
#endif
};

// How long something worked altogether, also while it still does
class WorkTime {
public:
    void begin();
    void end();
    qint64 milliseconds() const;

private:
    mutable std::mutex m_mutex;
    QElapsedTimer m_since;  // Invalid while it doesn't work
    qint64 m_nanoseconds = 0;
};

// main() of a server for StreamChat. Its own process, so that a crash (GPU
// drivers) or a slow model can't affect the chat. Serves one client and quits with it
int runModelServer(int argc, char* argv[], const QString& description, const ModelEngine::Factory& createEngine);

#endif // MODEL_SERVER_MAIN_H

#include "model_server_main.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QThread>
#include <QTimer>
#include <clocale>
#include <cstdio>
#include "process_usage.h"

void WorkTime::begin()
{
    std::lock_guard lock(m_mutex);
    m_since.start();
}

void WorkTime::end()
{
    std::lock_guard lock(m_mutex);
    m_nanoseconds += m_since.nsecsElapsed();
    m_since.invalidate();
}

qint64 WorkTime::milliseconds() const
{
    std::lock_guard lock(m_mutex);
    return (m_nanoseconds + (m_since.isValid() ? m_since.nsecsElapsed() : 0)) / 1000000;
}

#ifdef HAVE_LOCAL_MODELS
ggml_backend_dev_t ModelEngine::gpu()
{
    for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
        const ggml_backend_dev_t device = ggml_backend_dev_get(i);
        const auto type = ggml_backend_dev_type(device);
        if (type == GGML_BACKEND_DEVICE_TYPE_GPU || type == GGML_BACKEND_DEVICE_TYPE_IGPU) return device;
    }
    return nullptr;
}

void ModelEngine::logProblems(ggml_log_level level, const char* text, void*)
{
    if (level == GGML_LOG_LEVEL_ERROR || level == GGML_LOG_LEVEL_WARN) fputs(text, stderr);
}

namespace {

void loadLibraries()
{
    std::setlocale(LC_NUMERIC, "C");  // parakeet.cpp writes JSON with printf
    ggml_log_set(&ModelEngine::logProblems, nullptr);
    ggml_backend_load_all_from_path(QCoreApplication::applicationDirPath().toUtf8().constData());
}

QString gpuName()
{
    const ggml_backend_dev_t device = ModelEngine::gpu();
    return device ? ggml_backend_dev_description(device) : "";
}

void addGpuMemory(QJsonObject& stats)
{
    const ggml_backend_dev_t device = ModelEngine::gpu();
    if (!device) return;
    size_t free = 0, total = 0;
    ggml_backend_dev_memory(device, &free, &total);
    stats["gpuMemoryUsed"] = qint64(total - free);
    stats["gpuMemoryTotal"] = qint64(total);
}

}  // namespace
#else
namespace {

void loadLibraries() {}
QString gpuName() { return {}; }
void addGpuMemory(QJsonObject&) {}

}  // namespace
#endif

namespace {

QJsonObject statsOf(ModelEngine& engine, const ProcessUsage& usage, bool usesGpu)
{
    const ModelEngine::Work work = engine.work();
    QJsonObject stats = usage.measure();
    stats["event"] = "stats";
    stats["busy"] = work.busy;
    stats["done"] = work.done;
    stats["waiting"] = work.waiting;
    if (usesGpu) addGpuMemory(stats);
    return stats;
}

}  // namespace

int runModelServer(int argc, char* argv[], const QString& description, const ModelEngine::Factory& createEngine)
{
    QCoreApplication app(argc, argv);

    QCommandLineParser parser;
    parser.setApplicationDescription(description);
    parser.addHelpOption();
    parser.addOptions({
        {"socket", "Name of the local socket to listen on.", "name"},
        {"model", "The model to use.", "file or name"},
        {"service", "Use this service instead of a model on this computer. "
                    "Its API key is taken from $STREAMCHAT_API_KEY.", "name"},
        {"speakers", "Speech: also tell the speakers apart with this model.", "file"},
        {"cpu", "Don't use the GPU."},
        {"threads", "Number of CPU threads.", "count", QString::number(qBound(1, QThread::idealThreadCount() / 2, 8))},
    });
    parser.process(app);
    if (!parser.isSet("socket") || !parser.isSet("model")) parser.showHelp(1);

    ModelEngine::Options options;
    options.model = parser.value("model");
    options.service = parser.value("service");
    options.apiKey = qEnvironmentVariable("STREAMCHAT_API_KEY");
    options.speakerModel = parser.value("speakers");
    options.gpu = options.service.isEmpty() && !parser.isSet("cpu");
    options.threads = qMax(1, parser.value("threads").toInt());
    if (options.service.isEmpty()) loadLibraries();

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(parser.value("socket"))) {
        fprintf(stderr, "Can't listen: %s\n", qPrintable(server.errorString()));
        return 1;
    }

    QLocalSocket* client = nullptr;
    std::unique_ptr<ModelEngine> engine;
    std::unique_ptr<ProcessUsage> usage;
    QTimer statsTimer;
    statsTimer.setInterval(1000);
    QObject::connect(&statsTimer, &QTimer::timeout, &app, [&] {
        Frames::sendJson(client, statsOf(*engine, *usage, options.gpu));
    });
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        client = server.nextPendingConnection();
        server.close();
        engine = createEngine(options, [&](const QJsonObject& event) {
            QMetaObject::invokeMethod(&app, [&, event] {
                Frames::sendJson(client, event);
                if (event["event"] == "ready") {
                    usage = std::make_unique<ProcessUsage>(options.gpu ? gpuName() : QString());
                    statsTimer.start();
                }
                if (event["event"] == "error") {
                    client->flush();
                    app.exit(1);
                }
            }, Qt::QueuedConnection);
        });

        const auto receive = [&client, &engine] {
            Frames::Frame frame;
            while (engine && Frames::read(client, frame)) engine->handle(frame);
        };
        QObject::connect(client, &QLocalSocket::readyRead, &app, receive);
        QObject::connect(client, &QLocalSocket::disconnected, &app, &QCoreApplication::quit);
        receive();
    });
    QTimer::singleShot(30 * 1000, &app, [&client, &app] { if (!client) app.exit(1); });

    puts("listening");
    fflush(stdout);
    return app.exec();
}

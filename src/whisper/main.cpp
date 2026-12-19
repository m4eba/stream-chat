#include <QCommandLineParser>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QThread>
#include <QTimer>
#include <ggml-backend.h>
#include <whisper.h>
#include <cstdio>
#include <memory>
#include "recognizer.h"
#include "whisper_protocol.h"

// Speech recognition server for StreamChat. Its own process, so that a crash
// (GPU drivers) or a slow model can't affect the chat. Serves one client and
// quits with it.
int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    QCommandLineParser parser;
    parser.setApplicationDescription("Speech recognition server for StreamChat");
    parser.addHelpOption();
    parser.addOptions({
        {"socket", "Name of the local socket to listen on.", "name"},
        {"model", "Whisper model in ggml format.", "file"},
        {"vad-model", "Silero voice detection model in ggml format.", "file", app.applicationDirPath() + "/silero-vad.bin"},
        {"cpu", "Don't use the GPU."},
        {"threads", "Number of CPU threads.", "count", QString::number(qBound(1, QThread::idealThreadCount() / 2, 8))},
    });
    parser.process(app);
    if (!parser.isSet("socket") || !parser.isSet("model")) parser.showHelp(1);

    whisper_log_set([](ggml_log_level level, const char* text, void*) {
        if (level == GGML_LOG_LEVEL_ERROR || level == GGML_LOG_LEVEL_WARN) fputs(text, stderr);
    }, nullptr);
    ggml_backend_load_all_from_path(app.applicationDirPath().toUtf8().constData());

    Recognizer::Options options;
    options.model = parser.value("model");
    options.vadModel = parser.value("vad-model");
    options.gpu = !parser.isSet("cpu");
    options.threads = qMax(1, parser.value("threads").toInt());

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(parser.value("socket"))) {
        fprintf(stderr, "Can't listen: %s\n", qPrintable(server.errorString()));
        return 1;
    }

    QLocalSocket* client = nullptr;
    std::unique_ptr<Recognizer> recognizer;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        client = server.nextPendingConnection();
        server.close();
        recognizer = std::make_unique<Recognizer>(options, [&app, &client](const QJsonObject& event) {
            QMetaObject::invokeMethod(&app, [&app, &client, event] {
                WhisperProtocol::sendJson(client, event);
                if (event["event"] == "error") {
                    client->flush();
                    app.exit(1);
                }
            }, Qt::QueuedConnection);
        });

        const auto receive = [&client, &recognizer] {
            WhisperProtocol::Frame frame;
            while (WhisperProtocol::read(client, frame)) {
                if (frame.type == WhisperProtocol::FrameType::Audio) {
                    recognizer->addAudio(frame.stream(), frame.audio());
                    continue;
                }
                const QJsonObject message = frame.json();
                const auto stream = quint32(message["stream"].toInteger());
                if (message["command"] == "open") recognizer->open(stream, message["language"].toString("auto"));
                else if (message["command"] == "close") recognizer->close(stream);
            }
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

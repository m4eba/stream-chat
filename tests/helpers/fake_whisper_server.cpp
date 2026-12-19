#include <QCommandLineParser>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSet>
#include <cstdio>
#include "whisper/whisper_protocol.h"

// Talks like StreamChatWhisper, but "hears" the same sentence after one second of every stream.
// With FAKE_WHISPER_GPU_FAILS it only works without a GPU
int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"socket", "", "name"}, {"model", "", "file"}, {"cpu", ""}});
    parser.process(app);
    const bool fails = qEnvironmentVariableIsSet("FAKE_WHISPER_GPU_FAILS") && !parser.isSet("cpu");

    QLocalServer server;
    if (!server.listen(parser.value("socket"))) return 1;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        QLocalSocket* client = server.nextPendingConnection();
        QObject::connect(client, &QLocalSocket::disconnected, &app, &QCoreApplication::quit);
        if (fails) {
            app.exit(1);
            return;
        }
        QObject::connect(client, &QLocalSocket::readyRead, &app, [client, heard = QSet<qint64>()]() mutable {
            WhisperProtocol::Frame frame;
            while (WhisperProtocol::read(client, frame)) {
                if (frame.type != WhisperProtocol::FrameType::Audio) continue;
                const auto stream = qint64(frame.stream());
                if (heard.contains(stream)) continue;
                heard.insert(stream);
                WhisperProtocol::sendJson(client, {{"event", "preview"}, {"stream", stream}, {"text", "Hola"},
                                                   {"start", 1000}, {"end", 1500}});
                WhisperProtocol::sendJson(client, {{"event", "text"}, {"stream", stream}, {"text", "Hola a todos"},
                                                   {"language", "es"}, {"start", 1000}, {"end", 2000}, {"age", 2000}});
            }
        });
        WhisperProtocol::sendJson(client, {{"event", "ready"}, {"device", "fake"}});
    });
    puts("listening");
    fflush(stdout);
    return app.exec();
}

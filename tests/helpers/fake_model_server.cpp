#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonArray>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSet>
#include <QTimer>
#include <cstdio>
#include "whisper/whisper_protocol.h"

// Talks like StreamChatWhisper and StreamChatTranslator, but "hears" the same sentence after one second of
// every stream, and "translates" by putting the language before the text.
// It translates speech by telling which part it was.
// Tells that speech is missed in streams whose language is "ja,en".
// With --speakers another one says "Gracias" in the next second.
// With FAKE_MODEL_SERVER_GPU_FAILS it only works without a GPU
int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"socket", "", "name"}, {"model", "", "file"}, {"speakers", "", "file"}, {"cpu", ""}});
    parser.process(app);
    const bool fails = qEnvironmentVariableIsSet("FAKE_MODEL_SERVER_GPU_FAILS") && !parser.isSet("cpu");

    const bool speakers = parser.isSet("speakers");

    QLocalServer server;
    if (!server.listen(parser.value("socket"))) return 1;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        QLocalSocket* client = server.nextPendingConnection();
        QObject::connect(client, &QLocalSocket::disconnected, &app, &QCoreApplication::quit);
        if (fails) {
            app.exit(1);
            return;
        }
        auto hear = [client, speakers, heard = QSet<qint64>()](qint64 stream) mutable {
            Frames::sendJson(client, {{"event", "heard"}, {"stream", stream}, {"speech", 0.07}, {"tried", 12},
                                      {"understood", 3}});
            if (heard.contains(stream)) return;
            heard.insert(stream);
            Frames::sendJson(client, {{"event", "preview"}, {"stream", stream}, {"text", "Hola"}, {"certain", 2},
                                      {"start", 1000}, {"end", 1500}});
            if (!speakers) {
                Frames::sendJson(client, {{"event", "text"}, {"stream", stream}, {"text", "Hola a todos"},
                                          {"language", "es"}, {"start", 1000}, {"end", 2000}});
                return;
            }
            Frames::sendJson(client, {{"event", "speakers"}, {"stream", stream}, {"turns", QJsonArray()}, {"until", 0}});
            const QJsonArray sentences = {QJsonObject{{"length", 13}, {"end", 2000}},
                                          QJsonObject{{"length", 9}, {"end", 2900}}};
            Frames::sendJson(client, {{"event", "text"}, {"stream", stream}, {"text", "Hola a todos. Gracias."},
                                      {"language", "es"}, {"start", 1000}, {"end", 3000}, {"sentences", sentences}});
            const QJsonArray turns = {QJsonObject{{"speaker", 0}, {"start", 900}, {"end", 2000}},
                                      QJsonObject{{"speaker", 1}, {"start", 2100}, {"end", 2900}}};
            Frames::sendJson(client, {{"event", "speakers"}, {"stream", stream}, {"turns", turns}, {"until", 3000}});
        };
        auto translate = [client](const QJsonObject& request) {
            if (request.contains("stream")) {  // Speech
                const QString text = QString("%1 from %2 to %3").arg(request["language"].toString())
                                         .arg(request["start"].toInteger()).arg(request["end"].toInteger());
                Frames::sendJson(client, {{"event", "translated"}, {"stream", request["stream"]}, {"id", request["id"]},
                                          {"text", text}});
                return;
            }
            QJsonArray translations;
            for (const QJsonValue& text : request["texts"].toArray())
                translations.append(request["language"].toString() + ": " + text.toString());
            Frames::sendJson(client, {{"event", "translated"}, {"id", request["id"]}, {"translations", translations}});
        };
        QObject::connect(client, &QLocalSocket::readyRead, &app, [client, hear, translate]() mutable {
            Frames::Frame frame;
            while (Frames::read(client, frame)) {
                if (frame.type == Frames::Type::Audio) hear(WhisperProtocol::streamOf(frame));
                else if (frame.json()["command"] == "translate") translate(frame.json());
                else if (frame.json()["command"] == "open" && frame.json()["language"] == "ja,en"
                         && frame.json()["detection"] == "auto")
                    Frames::sendJson(client, {{"event", "detection"}, {"stream", frame.json()["stream"]},
                                              {"ignored", !frame.json()["ignored"].toBool()}});
            }
        });
        Frames::sendJson(client, {{"event", "ready"}, {"device", "fake"}, {"gpuShare", 0.75}});
        for (const int seconds : {0, 1}) {
            QTimer::singleShot(50 * seconds, client, [client, seconds] {
                Frames::sendJson(client, {{"event", "stats"}, {"busy", 25 * seconds}, {"done", 1000 * seconds},
                                          {"waiting", 0}, {"cpu", 10 + 10 * seconds}, {"memory", 300 << 20},
                                          {"fileMemory", 100 << 20}, {"gpuMemory", 1LL << 30}, {"gpuMemoryUsed", 2LL << 30}, {"gpuMemoryTotal", 4LL << 30}});
            });
        }
    });
    puts("listening");
    fflush(stdout);
    return app.exec();
}

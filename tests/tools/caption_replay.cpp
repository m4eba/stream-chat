#include <QApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>
#include <deque>
#include "captions/caption_service.h"
#include "core/caption_trace.h"
#include "core/shared_network.h"
#include "translation/translation_client.h"
#include "ui/player/caption_overlay.h"

// Plays a sound file to the captions like the player does with a VOD, and quits. Set STREAMCHAT_CAPTION_TRACE
// to see what they did, and XDG_CONFIG_HOME and XDG_DATA_HOME to not use your own settings and models
int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("StreamChat");
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("sound", "16 kHz mono signed 16-bit samples without a header.");
    parser.addOptions({{"speech", "Speech model, for example turbo.", "name", "turbo"},
                       {"translator", "local, whisper, openai or claude.", "name", "local"},
                       {"model", "The translator's model.", "name"},
                       {"to", "Language to translate to.", "name", "English"},
                       {"speakers", "Tell the speakers apart."}});
    parser.process(app);
    QFile file(parser.positionalArguments().value(0));
    if (!file.open(QIODevice::ReadOnly)) parser.showHelp(1);
    const QByteArray sound = file.readAll();

    auto* settings = SettingsManager::instance();
    settings->setSpeechModel(parser.value("speech"));
    settings->setSpeechLanguage("auto");
    settings->setSpeechStreaming(true);
    settings->setSpeechUsesGpu(true);
    settings->setSpeakerColors(parser.isSet("speakers"));
    settings->setTranslationLanguage(parser.value("to"));
    const QString translator = parser.value("translator");
    const auto backend = translator == "openai" ? TranslationBackend::OpenAiApi
        : translator == "claude" ? TranslationBackend::ClaudeApi
        : translator == "whisper" ? TranslationBackend::Whisper : TranslationBackend::Local;
    settings->setTranslationBackend(backend);
    settings->setTranslationUsesGpu(true);
    if (parser.isSet("model")) settings->setTranslationModel(backend, parser.value("model"));

    constexpr int BYTES_PER_SECOND = 2 * 16000;
    constexpr int PIECE = BYTES_PER_SECOND / 10;
    constexpr double SOUND_AHEAD = 8;  // Like StreamPlayer
    constexpr double AFTERWARDS = 12;  // For the last translations
    const double length = double(sound.size()) / BYTES_PER_SECOND;
    const QDateTime begin = QDateTime::currentDateTimeUtc();
    {
        CaptionOverlay overlay(PlatformType::Kick, "replay", false, nullptr);
        overlay.resize(1280, 720);
        overlay.setMode(CaptionMode::Both);
        overlay.setPlaying(true);  // Also shows it

        QElapsedTimer playing;
        qint64 sent = 0;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &overlay, [&] {
            if (!playing.isValid()) {
                if (!CaptionService::instance()->server().isReady()) return;
                if (backend != TranslationBackend::Whisper && !TranslationClient::instance()->server().isReady()) return;
                playing.start();
                CaptionTrace::write("play", {{"length", length}});
            }
            const double position = playing.elapsed() / 1000.0;
            for (; sent < sound.size() && double(sent) / BYTES_PER_SECOND < position + SOUND_AHEAD; sent += PIECE) {
                const double seconds = double(sent) / BYTES_PER_SECOND;
                overlay.addSound(sound.mid(sent, PIECE), {0, seconds}, begin.addMSecs(qRound64(1000 * seconds)));
            }
            overlay.setPosition({0, position});
            if (position > length + AFTERWARDS) QApplication::quit();
        });
        timer.start(33);
        QTimer::singleShot(qRound((length + 120) * 1000), &app, [] { QApplication::exit(2); });  // Not ready in time
        const int result = QApplication::exec();
        if (result != 0) return result;
    }
    CaptionService::shutdown();
    TranslationClient::shutdown();
    shutdownSharedNetwork();
    return 0;
}

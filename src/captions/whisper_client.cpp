#include "whisper_client.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonObject>
#include <QLocalServer>
#include <QUuid>
#include "core/logging.h"
#include "services/settings_manager.h"
#include "whisper/whisper_protocol.h"
#include "whisper_models.h"

WhisperClient::WhisperClient(QObject* parent)
    : QObject(parent)
{
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(IDLE_TIME);
    connect(&m_idleTimer, &QTimer::timeout, this, &WhisperClient::stop);
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(RETRY_DELAY);
    connect(&m_retryTimer, &QTimer::timeout, this, &WhisperClient::start);

    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] {
        if (currentConfig() == m_config) return;
        stop();
        m_gpuFailed = false;
        QTimer::singleShot(0, this, &WhisperClient::start);  // Several settings may change at once
    });
}

WhisperClient::~WhisperClient()
{
    stop();
}

WhisperClient::Config WhisperClient::currentConfig()
{
    const auto* settings = SettingsManager::instance();
    return {WhisperModel::find(settings->speechModel()).path(), settings->speechLanguage(), settings->speechUsesGpu()};
}

QString WhisperClient::serverProgram()
{
    const QString custom = qEnvironmentVariable("STREAMCHAT_WHISPER_SERVER");
    if (!custom.isEmpty()) return custom;
#ifdef Q_OS_WIN
    const QString name = "StreamChatWhisper.exe";
#else
    const QString name = "StreamChatWhisper";
#endif
    const QString appDir = QCoreApplication::applicationDirPath();
    for (const QString& dir : {appDir + "/whisper/", appDir + "/../lib/streamchat/"})
        if (QFileInfo::exists(dir + name)) return dir + name;
    return {};
}

void WhisperClient::open(quint32 stream)
{
    m_streams.insert(stream, 0);
    m_idleTimer.stop();
    if (m_ready) sendOpen(stream);
    else if (!m_process && !m_retryTimer.isActive()) start();
}

void WhisperClient::close(quint32 stream)
{
    if (!m_streams.remove(stream)) return;
    if (m_ready) WhisperProtocol::sendJson(m_socket, {{"command", "close"}, {"stream", qint64(stream)}});
    if (m_streams.isEmpty()) m_idleTimer.start();
}

qint64 WhisperClient::addAudio(quint32 stream, const QByteArray& samples)
{
    const auto sent = m_streams.find(stream);
    if (!m_ready || sent == m_streams.end() || m_socket->bytesToWrite() >= MAX_UNSENT) return -1;
    WhisperProtocol::sendAudio(m_socket, stream, samples);
    const qint64 before = *sent;
    *sent += samples.size() / 2;
    return before;
}

void WhisperClient::sendOpen(quint32 stream)
{
    m_streams[stream] = 0;
    WhisperProtocol::sendJson(m_socket,
                              {{"command", "open"}, {"stream", qint64(stream)}, {"language", m_config.language}});
}

void WhisperClient::start()
{
    if (m_process || m_streams.isEmpty()) return;

    m_config = currentConfig();
    const QString program = serverProgram();
    if (program.isEmpty()) return retryLater("This StreamChat was built without speech recognition");
    if (!QFileInfo::exists(m_config.model))
        return retryLater("Download a speech model in Settings → Captions & Translation");

    setStatus("Loading speech model...");
    m_serverError.clear();
    m_socketName = "streamchat-whisper-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QStringList arguments = {"--socket", m_socketName, "--model", m_config.model};
    if (!m_config.gpu || m_gpuFailed) arguments.append("--cpu");

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &WhisperClient::onServerOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        qCInfo(lcPlayer).noquote() << "[Whisper]" << QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    });
    connect(m_process, &QProcess::finished, this, &WhisperClient::onServerFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;  // finished() follows
        m_serverError = m_process->errorString();
        onServerFinished();
    });
    m_process->start(program, arguments);
}

void WhisperClient::stop()
{
    m_idleTimer.stop();
    m_retryTimer.stop();
    m_ready = false;
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (m_process) {
        // It holds nothing that needs to be saved, and may be busy for seconds
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
        m_process->deleteLater();
        m_process = nullptr;
        QLocalServer::removeServer(m_socketName);  // Left over if it was killed before connecting
    }
    setStatus({});
}

void WhisperClient::onServerOutput()
{
    if (m_socket || !m_process->readAllStandardOutput().contains("listening")) return;
    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::readyRead, this, &WhisperClient::onFramesArrived);
    m_socket->connectToServer(m_socketName);
}

void WhisperClient::onFramesArrived()
{
    WhisperProtocol::Frame frame;
    while (m_socket && WhisperProtocol::read(m_socket, frame)) {
        const QJsonObject message = frame.json();
        const QString event = message["event"].toString();
        const auto stream = quint32(message["stream"].toInteger());
        if (event == "ready") {
            qCInfo(lcPlayer) << "[Whisper] Ready on" << message["device"].toString();
            m_ready = true;
            for (quint32 opened : m_streams.keys()) sendOpen(opened);
            setStatus({});
        } else if (event == "error") {
            m_serverError = message["message"].toString();
        } else if (event == "text" && m_streams.contains(stream)) {
            emit textRecognized(stream, message["text"].toString(), message["language"].toString(),
                                message["start"].toInteger(), message["age"].toInt());
        } else if (event == "preview" && m_streams.contains(stream)) {
            emit textPreviewed(stream, message["text"].toString(), message["start"].toInteger());
        } else if (event == "slow" && m_streams.contains(stream)) {
            emit audioSkipped(stream);
        }
    }
}

void WhisperClient::onServerFinished()
{
    if (m_socket) onFramesArrived();  // Its last words
    const QString error = m_serverError.isEmpty() ? QString("The speech recognition stopped") : m_serverError;
    qCWarning(lcPlayer) << "[Whisper] Server quit:" << error;
    stop();

    if (m_config.gpu && !m_gpuFailed) {
        // Usually a driver problem, or not enough memory
        m_gpuFailed = true;
        start();
    } else {
        retryLater(error);
    }
}

void WhisperClient::retryLater(const QString& status)
{
    setStatus(status);
    if (!m_streams.isEmpty()) m_retryTimer.start();
}

void WhisperClient::setStatus(const QString& status)
{
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

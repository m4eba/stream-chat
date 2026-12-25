#include "model_server.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QLocalServer>
#include <QUuid>
#include "core/caption_trace.h"
#include "core/logging.h"
#include "frames.h"
#include "local_model.h"
#include "services/settings_manager.h"

ModelServer::ModelServer(const Kind& kind, QObject* parent)
    : QObject(parent)
    , m_kind(kind)
{
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(IDLE_TIME);
    connect(&m_idleTimer, &QTimer::timeout, this, &ModelServer::stop);
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(RETRY_DELAY);
    connect(&m_retryTimer, &QTimer::timeout, this, &ModelServer::start);

    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, &ModelServer::applySettings);
    connect(ModelDownload::shared(), &ModelDownload::finished, this, &ModelServer::applySettings);
}

void ModelServer::applySettings()
{
    if (m_kind.config() == m_config) return;
    stop();
    m_gpuFailed = false;
    QTimer::singleShot(0, this, &ModelServer::start);  // Several settings may change at once
}

ModelServer::~ModelServer()
{
    disconnect();
    stop();
}

QString ModelServer::program() const
{
    const QString custom = qEnvironmentVariable(m_kind.variable);
    if (!custom.isEmpty()) return custom;
#ifdef Q_OS_WIN
    const QString name = m_kind.program + ".exe";
#else
    const QString name = m_kind.program;
#endif
    const QString appDir = QCoreApplication::applicationDirPath();
    // The build, the Windows package and the Linux installation
    for (const QString& dir : {appDir + "/local-models/", appDir + "/", appDir + "/../lib/streamchat/"})
        if (QFileInfo::exists(dir + name)) return dir + name;
    return {};
}

void ModelServer::setNeeded(bool needed)
{
    m_needed = needed;
    if (!needed) {
        if (!m_idleTimer.isActive()) m_idleTimer.start();
        return;
    }
    m_idleTimer.stop();
    if (!m_process && !m_retryTimer.isActive()) start();
}

void ModelServer::start()
{
    if (m_process || !m_needed) return;

    m_config = m_kind.config();
    const QString program = this->program();
    if (program.isEmpty()) return retryLater("This StreamChat was built without " + m_kind.purpose);
    const bool local = m_config.service.isEmpty();
    if (local && !QFileInfo::exists(m_config.model)) return retryLater(m_kind.modelMissing);

    setStatus((local ? "Loading the " : "Starting the ") + m_kind.purpose + "...");
    m_error.clear();
    m_socketName = m_kind.program.toLower() + '-' + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QStringList arguments = {"--socket", m_socketName, "--model", m_config.model};
    if (!m_config.gpu || m_gpuFailed) arguments.append("--cpu");
    if (!local) arguments << "--service" << m_config.service;
    if (!m_config.speakerModel.isEmpty()) arguments << "--speakers" << m_config.speakerModel;

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &ModelServer::onOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        qCInfo(lcPlayer).noquote() << '[' + m_kind.program + ']'
                                   << QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    });
    connect(m_process, &QProcess::finished, this, &ModelServer::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;  // finished() follows
        m_error = m_process->errorString();
        onFinished();
    });
    if (!m_config.apiKey.isEmpty()) {
        // Others can see the arguments
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("STREAMCHAT_API_KEY", m_config.apiKey);
        m_process->setProcessEnvironment(environment);
    }
    m_process->start(program, arguments);
}

void ModelServer::stop()
{
    m_idleTimer.stop();
    m_retryTimer.stop();
    m_ready = false;
    const bool quits = m_socket && !m_config.service.isEmpty();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (m_process) {
        // It holds nothing that needs to be saved. A local model may be busy for seconds,
        // but with a service it quits at once without its client, and stops its own programs
        m_process->disconnect(this);
        if (!quits || !m_process->waitForFinished(1000)) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
        m_process->deleteLater();
        m_process = nullptr;
        QLocalServer::removeServer(m_socketName);  // Left over if it was killed before connecting
        emit stopped();
    }
    setStatus({});
}

void ModelServer::onOutput()
{
    if (m_socket || !m_process->readAllStandardOutput().contains("listening")) return;
    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::readyRead, this, &ModelServer::onFramesArrived);
    m_socket->connectToServer(m_socketName);
}

void ModelServer::onFramesArrived()
{
    Frames::Frame frame;
    while (m_socket && Frames::read(m_socket, frame)) {
        const QJsonObject event = frame.json();
        if (event["event"] == "ready") {
            qCInfo(lcPlayer).noquote() << '[' + m_kind.program + "] Ready on" << event["device"].toString();
            m_stats.start(event);
            m_ready = true;
            setStatus({});
            emit ready();
        } else if (event["event"] == "stats") {
            m_stats.addStats(event);
        } else if (event["event"] == "error") {
            m_error = event["message"].toString();
        } else {
            CaptionTrace::write(m_kind.program, event);
            emit eventReceived(event);
        }
    }
}

void ModelServer::onFinished()
{
    if (m_socket) onFramesArrived();  // Its last words
    ++m_crashes;
    const QString error = m_error.isEmpty() ? "The " + m_kind.purpose + " stopped" : m_error;
    qCWarning(lcPlayer).noquote() << '[' + m_kind.program + "] Quit:" << error;
    stop();

    if (m_config.gpu && !m_gpuFailed) {
        // Usually a driver problem, or not enough memory
        m_gpuFailed = true;
        start();
    } else {
        retryLater(error);
    }
}

void ModelServer::retryLater(const QString& error)
{
    setStatus(error);
    if (m_needed) m_retryTimer.start();
    emit failed(error);
}

void ModelServer::setStatus(const QString& status)
{
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

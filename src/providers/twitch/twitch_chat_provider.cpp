#include "twitch_chat_provider.h"
#include "core/logging.h"
#include "services/badge_cache.h"
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QUuid>
#include <QProcessEnvironment>

const QString TwitchChatProvider::IRC_URL = QStringLiteral("wss://irc-ws.chat.twitch.tv:443");

TwitchChatProvider::TwitchChatProvider(QObject* parent)
    : ChatProvider(parent)
    , m_webSocket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
    , m_api(new TwitchApi(this))
    , m_pingTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
    , m_ircUrl(qEnvironmentVariableIsEmpty("STREAMCHAT_TWITCH_IRC_URL")
                   ? IRC_URL : qEnvironmentVariable("STREAMCHAT_TWITCH_IRC_URL"))
{
    QObject::connect(m_webSocket, &QWebSocket::connected, this, &TwitchChatProvider::onConnected);
    QObject::connect(m_webSocket, &QWebSocket::disconnected, this, &TwitchChatProvider::onDisconnected);
    QObject::connect(m_webSocket, &QWebSocket::textMessageReceived, this, &TwitchChatProvider::onTextMessageReceived);
    QObject::connect(m_webSocket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this, &TwitchChatProvider::onError);

    m_pingTimer->setInterval(60000); // Ping every 60 seconds
    QObject::connect(m_pingTimer, &QTimer::timeout, this, &TwitchChatProvider::onPingTimer);

    m_reconnectTimer->setSingleShot(true);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, &TwitchChatProvider::reconnectToChannel);

    // API signals for channel info
    QObject::connect(m_api, &TwitchApi::usersReceived, this, &TwitchChatProvider::onUsersReceived);
    QObject::connect(m_api, &TwitchApi::streamsReceived, this, &TwitchChatProvider::onStreamsReceived);
}

TwitchChatProvider::~TwitchChatProvider()
{
    disconnectFromChannel();
}

void TwitchChatProvider::setClientId(const QString& clientId)
{
    m_clientId = clientId;
    m_api->setClientId(clientId);
}

void TwitchChatProvider::setAuthState(AuthStatePtr authState)
{
    const auto before = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authState);
    m_authState = authState;
    if (auto auth = std::dynamic_pointer_cast<AuthenticatedAuthState>(authState)) {
        m_api->setAccessToken(auth->accessToken());
        if (before && before->accessToken() != auth->accessToken()) retryLogin();
    }
}

// With a new token, unless the old one still worked
void TwitchChatProvider::retryLogin()
{
    if (m_channelName.isEmpty() || m_connectionState == ConnectionState::Connected ||
        m_connectionState == ConnectionState::Disconnected) return;
    m_shouldReconnect = true;
    m_reconnectAttempts = 0;
    m_reconnectTimer->stop();
    if (m_webSocket->state() == QAbstractSocket::ConnectedState) m_webSocket->abort();  // Used the old one. Reconnects
    else if (m_webSocket->state() == QAbstractSocket::UnconnectedState) reconnectToChannel();
}

void TwitchChatProvider::connectToChannel(const QString& channelId, const QString& channelName)
{
    qCDebug(lcTwitch) << "[Twitch] connectToChannel called - channelId:" << channelId << "channelName:" << channelName;

    disconnectFromChannel();
    m_shouldReconnect = true;

    static const QRegularExpression channelPattern("^[A-Za-z0-9_]+$");
    if (!channelPattern.match(channelName).hasMatch()) {
        m_shouldReconnect = false;
        setConnectionState(ConnectionState::Error);
        emit errorOccurred("Invalid Twitch channel name");
        return;
    }
    m_channelId = channelId;
    m_channelName = channelName.toLower();
    m_reconnectAttempts = 0;

    setConnectionState(ConnectionState::Connecting);
    qCDebug(lcTwitch) << "[Twitch] Opening WebSocket connection to" << m_ircUrl;
    m_webSocket->open(QUrl(m_ircUrl));

    // Load badges from proxy cache
    BadgeCache::instance()->loadGlobalBadges();
    BadgeCache::instance()->loadChannelBadges(channelName);

    // Fetch channel info (profile pic, live status)
    m_profileImageUrl = QUrl();
    m_pendingStreamFetch = true;
    m_api->getUsers({channelName});
}

void TwitchChatProvider::setChannel(const QString& channelId, const QString& channelName)
{
    m_channelId = channelId;
    m_channelName = channelName.toLower();
}

void TwitchChatProvider::disconnectFromChannel()
{
    m_shouldReconnect = false;
    setConnectionState(ConnectionState::Disconnected);
    m_pingTimer->stop();
    m_reconnectTimer->stop();

    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->abort();
    }

    setConnectionState(ConnectionState::Disconnected);
}

void TwitchChatProvider::reconnectToChannel()
{
    if (!m_shouldReconnect) return;
    m_pingTimer->stop();
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        m_shouldReconnect = false;
        setConnectionState(ConnectionState::Error);
        emit errorOccurred("Maximum reconnection attempts reached");
        return;
    }
    if (m_webSocket->state() != QAbstractSocket::UnconnectedState) {
        m_webSocket->abort();
        return;
    }
    setConnectionState(ConnectionState::Reconnecting);
    m_webSocket->open(QUrl(m_ircUrl));
}

void TwitchChatProvider::sendMessage(const QString& message)
{
    if (m_connectionState != ConnectionState::Connected) {
        return;
    }

    if (message.contains('\r') || message.contains('\n')) {
        emit errorOccurred("Messages cannot contain IRC line breaks");
        return;
    }
    QString cmd = QString("PRIVMSG #%1 :%2").arg(m_channelName, message);
    m_webSocket->sendTextMessage(cmd);
}

void TwitchChatProvider::sendReply(const QString& message, const QString& replyToId)
{
    if (m_connectionState != ConnectionState::Connected) {
        return;
    }

    static const QRegularExpression replyIdPattern("^[A-Za-z0-9-]+$");
    if (message.contains('\r') || message.contains('\n') || !replyIdPattern.match(replyToId).hasMatch()) {
        emit errorOccurred("Invalid reply message or identifier");
        return;
    }
    QString cmd = QString("@reply-parent-msg-id=%1 PRIVMSG #%2 :%3")
        .arg(replyToId, m_channelName, message);
    m_webSocket->sendTextMessage(cmd);
}

void TwitchChatProvider::setConnectionState(ConnectionState state)
{
    if (m_connectionState != state) {
        qCDebug(lcTwitch) << "[Twitch] Connection state:" << static_cast<int>(m_connectionState) << "->" << static_cast<int>(state);
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

void TwitchChatProvider::onConnected()
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket connected, authenticating...";
    authenticate();
}

void TwitchChatProvider::authenticate()
{
    // Request capabilities
    qCDebug(lcTwitch) << "[Twitch] Requesting IRC capabilities";
    m_webSocket->sendTextMessage("CAP REQ :twitch.tv/membership twitch.tv/tags twitch.tv/commands");

    // Authenticate
    QString token = "SCHMOOPIIE"; // Anonymous token
    QString nick = "justinfan" + QString::number(QRandomGenerator::global()->bounded(10000, 99999));

    if (m_authState && m_authState->isAuthenticated()) {
        auto auth = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authState);
        if (auth) {
            token = "oauth:" + auth->accessToken();
            nick = auth->username();
            qCDebug(lcTwitch) << "[Twitch] Authenticating as" << nick;
        }
    } else {
        qCDebug(lcTwitch) << "[Twitch] Authenticating anonymously as" << nick;
    }

    m_webSocket->sendTextMessage("PASS " + token);
    m_webSocket->sendTextMessage("NICK " + nick);

    joinChannel();
}

void TwitchChatProvider::joinChannel()
{
    if (!m_channelName.isEmpty()) {
        qCDebug(lcTwitch) << "[Twitch] Joining channel #" << m_channelName;
        m_webSocket->sendTextMessage("JOIN #" + m_channelName);
    } else {
        qCDebug(lcTwitch) << "[Twitch] No channel name set, skipping JOIN";
    }
}

void TwitchChatProvider::onDisconnected()
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket disconnected";
    m_pingTimer->stop();

    if (!m_shouldReconnect || m_reconnectTimer->isActive()) return;
    setConnectionState(ConnectionState::Reconnecting);
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
        reconnectToChannel();
        return;
    }
    m_reconnectTimer->start(qMin(1000 * (1 << m_reconnectAttempts++), 30000));
}

void TwitchChatProvider::onError(QAbstractSocket::SocketError error)
{
    qCDebug(lcTwitch) << "[Twitch] WebSocket error:" << error << m_webSocket->errorString();
    emit errorOccurred(m_webSocket->errorString());
    if (m_webSocket->state() == QAbstractSocket::UnconnectedState) onDisconnected();
}

void TwitchChatProvider::onPingTimer()
{
    m_webSocket->sendTextMessage("PING :tmi.twitch.tv");
}

void TwitchChatProvider::onTextMessageReceived(const QString& message)
{
    QStringList lines = message.split("\r\n", Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        emit rawMessageReceived(line);
        parseIrcMessage(line);
    }
}

void TwitchChatProvider::onUsersReceived(const QJsonArray& users)
{
    if (users.isEmpty()) {
        qCDebug(lcTwitch) << "[Twitch] No user info received for" << m_channelName;
        return;
    }

    QJsonObject user = users[0].toObject();
    QString login = user["login"].toString().toLower();

    // Make sure this is for our channel
    if (login != m_channelName) {
        return;
    }

    m_profileImageUrl = QUrl(user["profile_image_url"].toString());
    QString broadcasterId = user["id"].toString();

    qCDebug(lcTwitch) << "[Twitch] Profile pic for" << m_channelName << ":" << m_profileImageUrl.toString().left(60);

    // Now fetch stream status
    if (m_pendingStreamFetch && !broadcasterId.isEmpty()) {
        m_api->getStreams({broadcasterId});
    }
}

void TwitchChatProvider::onStreamsReceived(const QJsonArray& streams)
{
    if (!m_pendingStreamFetch) {
        return;
    }
    m_pendingStreamFetch = false;

    bool isLive = false;
    int viewerCount = 0;

    // Check if our channel is in the streams array
    for (const QJsonValue& val : streams) {
        QJsonObject stream = val.toObject();
        QString login = stream["user_login"].toString().toLower();
        if (login == m_channelName) {
            isLive = true;
            viewerCount = stream["viewer_count"].toInt();
            break;
        }
    }

    qCDebug(lcTwitch) << "[Twitch] Channel" << m_channelName << "is live:" << isLive << "viewers:" << viewerCount;

    // Emit the channel info signal
    emit channelInfoUpdated(m_profileImageUrl, isLive, viewerCount);
}

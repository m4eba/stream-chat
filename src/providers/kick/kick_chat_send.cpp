#include "kick_chat_provider.h"
#include "core/logging.h"
#include "core/shared_network.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUuid>

// The input is already empty by now, so the chat has to tell that the message is lost
void KickChatProvider::failSending(const QString& reason)
{
    const QString text = "Message not sent: " + reason;
    ChatMessage notice(QUuid::createUuid().toString(), m_channelId, ChatUser("system", "system", "System", PlatformType::Kick),
                       text, PlatformType::Kick);
    notice.setMessageType(MessageType::System);
    emit errorOccurred(text);
    emit messageReceived(notice);
}

void KickChatProvider::sendChatRequest(const QString& message, const QString& replyToId)
{
    if (!m_authState || !m_authState->isAuthenticated()) {
        failSending("Sending messages requires authentication");
        return;
    }

    if (m_broadcasterUserId.isEmpty()) {
        failSending("No broadcaster ID - channel not connected");
        return;
    }

    auto authState = std::dynamic_pointer_cast<AuthenticatedAuthState>(m_authState);
    if (!authState) {
        failSending("Invalid authentication state");
        return;
    }

    QString accessToken = authState->accessToken();
    if (accessToken.isEmpty() || authState->isExpired()) {
        failSending("Access token missing or expired");
        return;
    }

    qCDebug(lcKick) << "[Kick] Sending message to broadcaster:" << m_broadcasterUserId;

    // Kick Official API: POST /public/v1/chat
    QNetworkRequest request(m_chatApiUrl);
    request.setTransferTimeout(30000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", QString("Bearer %1").arg(accessToken).toUtf8());

    QJsonObject body;
    body["broadcaster_user_id"] = m_broadcasterUserId.toLongLong();
    body["content"] = message;
    body["type"] = "user";

    if (!replyToId.isEmpty()) {
        body["reply_to_message_id"] = replyToId;
    }

    QByteArray postData = QJsonDocument(body).toJson(QJsonDocument::Compact);
    qCDebug(lcKick) << "[Kick] Chat request body:" << postData;

    QNetworkReply* reply = sharedNetworkManager()->post(request, postData);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();

        QByteArray responseData = reply->readAll();
        int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        qCDebug(lcKick) << "[Kick] Chat response status:" << statusCode;
        qCDebug(lcKick) << "[Kick] Chat response body:" << responseData;

        if (reply->error() != QNetworkReply::NoError) {
            qCDebug(lcKick) << "[Kick] Send message failed:" << reply->errorString();
            const QString reason = QJsonDocument::fromJson(responseData).object()["message"].toString();
            failSending(reason.isEmpty() ? reply->errorString() : reason);
            return;
        }

        QJsonDocument doc = QJsonDocument::fromJson(responseData);
        QJsonObject obj = doc.object();

        // Check response: { "data": { "is_sent": true, "message_id": "..." }, "message": "OK" }
        QJsonObject data = obj["data"].toObject();
        if (!doc.isObject() || !data["is_sent"].toBool(false)) {
            qCDebug(lcKick) << "[Kick] Send message rejected:" << obj["message"].toString();
            failSending(obj["message"].toString());
            return;
        }

        qCDebug(lcKick) << "[Kick] Message sent successfully, id:" << data["message_id"].toString();
    });
}

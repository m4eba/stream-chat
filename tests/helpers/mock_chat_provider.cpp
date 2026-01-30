#include "mock_chat_provider.h"
#include "core/models/chat_message.h"
#include "core/models/connection_state.h"
#include "core/models/platform_type.h"

MockChatProvider::MockChatProvider(PlatformType platform, QObject* parent)
    : ChatProvider(parent), m_platform(platform), m_state(ConnectionState::Disconnected) {
}

void MockChatProvider::connectToChannel(const QString& channelId, const QString& channelName) {
    m_channelId = channelId;
    m_channelName = channelName;

    // Simulate connection established
    simulateConnectionStateChange(ConnectionState::Connected);
}

void MockChatProvider::disconnectFromChannel() {
    simulateConnectionStateChange(ConnectionState::Disconnected);
    m_channelName.clear();
    m_channelId.clear();
}

void MockChatProvider::sendMessage(const QString& message) {
    if (m_state == ConnectionState::Connected) {
        m_sentMessages.append(message);
    }
}

void MockChatProvider::simulateMessage(const ChatMessage& message) {
    // Emit the message as if received from the provider
    emit messageReceived(message);
}

void MockChatProvider::simulateConnectionStateChange(ConnectionState state) {
    if (m_state == state) {
        return;
    }

    m_state = state;
    emit connectionStateChanged(state);
}

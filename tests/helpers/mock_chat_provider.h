#ifndef MOCK_CHAT_PROVIDER_H
#define MOCK_CHAT_PROVIDER_H

#include "providers/chat_provider.h"
#include <QStringList>

class ChatMessage;
enum class PlatformType;
enum class ConnectionState;

/**
 * Mock chat provider for testing chat functionality in isolation
 */
class MockChatProvider : public ChatProvider {
    Q_OBJECT

public:
    explicit MockChatProvider(PlatformType platform = PlatformType::Twitch, QObject* parent = nullptr);
    ~MockChatProvider() override = default;

    // ChatProvider interface
    PlatformType platform() const override { return m_platform; }
    ConnectionState connectionState() const override { return m_state; }

    void connectToChannel(const QString& channelId, const QString& channelName) override;
    void disconnectFromChannel() override;
    void sendMessage(const QString& message) override;
    void reconnectToChannel() override {}
    void sendReply(const QString& message, const QString& replyToId) override {}
    QString currentChannelId() const override { return m_channelId; }
    void setAuthState(AuthStatePtr authState) override {}
    AuthStatePtr authState() const override { return nullptr; }

    // Test-specific methods
    /**
     * Simulate receiving a message from the chat provider
     */
    void simulateMessage(const ChatMessage& message);

    /**
     * Simulate connection state changes
     */
    void simulateConnectionStateChange(ConnectionState state);

    /**
     * Get list of all messages sent through the mock
     */
    QStringList sentMessages() const { return m_sentMessages; }

    /**
     * Clear sent messages history
     */
    void clearSentMessages() { m_sentMessages.clear(); }

    /**
     * Get current simulated channel name
     */
    QString currentChannelName() const { return m_channelName; }

    /**
     * Check if mock is connected
     */
    bool isConnected() const { return m_state == ConnectionState::Connected; }

private:
    PlatformType m_platform;
    ConnectionState m_state = ConnectionState::Disconnected;
    QString m_channelName;
    QString m_channelId;
    QStringList m_sentMessages;
};

#endif // MOCK_CHAT_PROVIDER_H

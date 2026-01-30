#include <QtTest/QtTest>
#include "helpers/mock_chat_provider.h"
#include "fixtures/message_fixtures.h"

class TestChatFlow : public QObject {
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void testMessageReception();
    void testMultipleMessages();
    void testMessageContent();
    void testProviderPlatform();
    void testConnectionAndDisconnection();

private:
    MockChatProvider* m_provider = nullptr;
};

void TestChatFlow::init() {
    m_provider = new MockChatProvider(PlatformType::Twitch);
}

void TestChatFlow::cleanup() {
    if (m_provider) {
        delete m_provider;
        m_provider = nullptr;
    }
}

void TestChatFlow::testMessageReception() {
    QVERIFY(m_provider != nullptr);
    QCOMPARE(m_provider->platform(), PlatformType::Twitch);

    ChatMessage msg = Fixtures::simpleChatMessage("Hello world");
    QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

    m_provider->simulateMessage(msg);

    QCOMPARE(spy.count(), 1);
    QVERIFY(spy.isValid());
}

void TestChatFlow::testMultipleMessages() {
    QVERIFY(m_provider != nullptr);

    QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));

    for (int i = 0; i < 5; ++i) {
        ChatMessage msg = Fixtures::simpleChatMessage("Message " + QString::number(i));
        m_provider->simulateMessage(msg);
    }

    QCOMPARE(spy.count(), 5);
    QVERIFY(spy.count() == 5);
}

void TestChatFlow::testMessageContent() {
    QVERIFY(m_provider != nullptr);

    const QString expectedContent = "Test message content";
    ChatMessage msg = Fixtures::simpleChatMessage(expectedContent, "user123", "testuser");

    QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));
    m_provider->simulateMessage(msg);

    // Verify signal fired with correct message
    QCOMPARE(spy.count(), 1);
    QCOMPARE(msg.rawContent(), expectedContent);
    QCOMPARE(msg.user().username(), QString("testuser"));
}

void TestChatFlow::testProviderPlatform() {
    QVERIFY(m_provider != nullptr);

    // Should be Twitch as per init()
    QCOMPARE(m_provider->platform(), PlatformType::Twitch);

    // Create a Kick provider to verify it differs
    MockChatProvider kickProvider(PlatformType::Kick);
    QCOMPARE(kickProvider.platform(), PlatformType::Kick);
    QVERIFY(kickProvider.platform() != m_provider->platform());
}

void TestChatFlow::testConnectionAndDisconnection() {
    QVERIFY(m_provider != nullptr);

    // Initially disconnected
    QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);
    QVERIFY(!m_provider->isConnected());

    // Connect to channel
    m_provider->connectToChannel("channel-123", "testchannel");
    QCOMPARE(m_provider->connectionState(), ConnectionState::Connected);
    QVERIFY(m_provider->isConnected());
    QCOMPARE(m_provider->currentChannelName(), QString("testchannel"));

    // Disconnect
    m_provider->disconnectFromChannel();
    QCOMPARE(m_provider->connectionState(), ConnectionState::Disconnected);
    QVERIFY(!m_provider->isConnected());
}

QTEST_MAIN(TestChatFlow)
#include "test_chat_flow.moc"

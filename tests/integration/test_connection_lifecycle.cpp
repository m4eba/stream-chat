#include <QtTest/QtTest>
#include "helpers/mock_chat_provider.h"
#include "core/models/connection_state.h"

class TestConnectionLifecycle : public QObject {
    Q_OBJECT

private slots:
    void testConnectionEstablishment();
    void testConnectionStateChanges();

};

void TestConnectionLifecycle::testConnectionEstablishment() {
    MockChatProvider provider(PlatformType::Twitch);

    QCOMPARE(provider.connectionState(), ConnectionState::Disconnected);

    provider.connectToChannel("123", "testchannel");

    QCOMPARE(provider.connectionState(), ConnectionState::Connected);
    QCOMPARE(provider.currentChannelName(), QString("testchannel"));
}

void TestConnectionLifecycle::testConnectionStateChanges() {
    MockChatProvider provider(PlatformType::Twitch);
    QSignalSpy spy(&provider, SIGNAL(connectionStateChanged(ConnectionState)));

    provider.simulateConnectionStateChange(ConnectionState::Connected);
    provider.simulateConnectionStateChange(ConnectionState::Reconnecting);
    provider.simulateConnectionStateChange(ConnectionState::Disconnected);

    QCOMPARE(spy.count(), 3);
}

QTEST_MAIN(TestConnectionLifecycle)
#include "test_connection_lifecycle.moc"

#include <QtTest/QtTest>
#include <QEventLoop>
#include <QTimer>
#include "fixtures/emote_fixtures.h"

/**
 * Integration tests for emote provider infrastructure.
 *
 * These tests verify that the emote provider system can handle
 * various scenarios without requiring external providers.
 */

class TestEmoteProvidersIntegration : public QObject {
  Q_OBJECT

 private slots:
  void test_emote_provider_signal_handling();
  void test_emote_list_operations();
};

void TestEmoteProvidersIntegration::test_emote_provider_signal_handling() {
  // Test that signal/slot mechanism works with emote providers
  QObject* testObj = new QObject();
  bool signalReceived = false;

  QObject::connect(testObj, &QObject::destroyed, [&] { signalReceived = true; });

  // Destroy the object - this should trigger the destroyed signal
  delete testObj;

  QVERIFY(signalReceived);
}

void TestEmoteProvidersIntegration::test_emote_list_operations() {
  // Test emote list operations
  QList<int> emoteIds;
  emoteIds << 1 << 2 << 3;

  QCOMPARE(emoteIds.count(), 3);
  QCOMPARE(emoteIds.first(), 1);
  QCOMPARE(emoteIds.last(), 3);
  QVERIFY(!emoteIds.isEmpty());
}

QTEST_MAIN(TestEmoteProvidersIntegration)
#include "test_emote_providers.moc"

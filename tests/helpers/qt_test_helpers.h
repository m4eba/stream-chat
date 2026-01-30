#ifndef QT_TEST_HELPERS_H
#define QT_TEST_HELPERS_H

#include <QString>
#include <QSignalSpy>
#include <QTest>

/**
 * Common Qt test utilities for cross-test functionality
 */

namespace TestHelpers {

/**
 * Wait for a signal with timeout and optional message checking
 */
bool waitForSignal(QSignalSpy& spy, int expectedCount = 1, int timeout = 1000);

/**
 * Compare two QSignalSpy argument values
 */
bool signalArgumentEquals(const QSignalSpy& spy, int callIndex, int argIndex, const QVariant& expected);

/**
 * Get signal argument as specific type
 */
template<typename T>
T getSignalArgument(const QSignalSpy& spy, int callIndex, int argIndex) {
    if (spy.count() <= callIndex || spy[callIndex].count() <= argIndex) {
        return T();
    }
    return spy[callIndex][argIndex].value<T>();
}

/**
 * Create a temporary Qt resource file for testing
 */
QString createTempResourceFile(const QString& content);

/**
 * Clean up temporary test resources
 */
void cleanupTempResources();

}

#endif // QT_TEST_HELPERS_H

#ifndef SIGNAL_SPY_HELPERS_H
#define SIGNAL_SPY_HELPERS_H

#include <QSignalSpy>
#include <QVariant>

/**
 * Utilities for working with QSignalSpy in tests
 */

namespace SignalSpyHelpers {

/**
 * Verify a signal was emitted with specific arguments
 */
bool verifySignalEmitted(QSignalSpy& spy, const QVariantList& expectedArgs);

/**
 * Get first argument of first signal emission
 */
QVariant getFirstArgument(const QSignalSpy& spy);

/**
 * Get specific argument from specific emission
 */
QVariant getArgument(const QSignalSpy& spy, int emissionIndex, int argIndex);

/**
 * Wait for signal with count verification
 */
bool waitForSignalCount(QSignalSpy& spy, int expectedCount, int timeout = 1000);

}

#endif // SIGNAL_SPY_HELPERS_H

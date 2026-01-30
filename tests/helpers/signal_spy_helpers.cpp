#include "signal_spy_helpers.h"
#include <QSignalSpy>
#include <QTest>

namespace SignalSpyHelpers {

bool verifySignalEmitted(QSignalSpy& spy, const QVariantList& expectedArgs) {
    if (spy.isEmpty()) {
        return false;
    }

    const QList<QVariant>& lastEmission = spy.last();
    if (lastEmission.size() != expectedArgs.size()) {
        return false;
    }

    for (int i = 0; i < expectedArgs.size(); ++i) {
        if (lastEmission[i] != expectedArgs[i]) {
            return false;
        }
    }

    return true;
}

QVariant getFirstArgument(const QSignalSpy& spy) {
    if (spy.isEmpty() || spy.first().isEmpty()) {
        return QVariant();
    }
    return spy.first().first();
}

QVariant getArgument(const QSignalSpy& spy, int emissionIndex, int argIndex) {
    if (emissionIndex < 0 || emissionIndex >= spy.count()) {
        return QVariant();
    }

    const QList<QVariant>& emission = spy[emissionIndex];
    if (argIndex < 0 || argIndex >= emission.count()) {
        return QVariant();
    }

    return emission[argIndex];
}

bool waitForSignalCount(QSignalSpy& spy, int expectedCount, int timeout) {
    // Keep checking until we have the expected count or timeout
    int elapsed = 0;
    const int checkInterval = 50; // Check every 50ms

    while (spy.count() < expectedCount && elapsed < timeout) {
        QTest::qWait(checkInterval);
        elapsed += checkInterval;
    }

    return spy.count() >= expectedCount;
}

}

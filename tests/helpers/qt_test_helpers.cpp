#include "qt_test_helpers.h"
#include <QSignalSpy>
#include <QTest>
#include <QTemporaryFile>
#include <QFileInfo>

namespace TestHelpers {

bool waitForSignal(QSignalSpy& spy, int expectedCount, int timeout) {
    if (!spy.wait(timeout)) {
        return false;
    }
    return spy.count() >= expectedCount;
}

bool signalArgumentEquals(const QSignalSpy& spy, int callIndex, int argIndex, const QVariant& expected) {
    if (spy.count() <= callIndex) {
        return false;
    }
    if (spy[callIndex].count() <= argIndex) {
        return false;
    }
    return spy[callIndex][argIndex] == expected;
}

QString createTempResourceFile(const QString& content) {
    QTemporaryFile file;
    if (!file.open()) {
        return QString();
    }
    file.write(content.toUtf8());
    file.flush();

    // Keep file alive by not deleting on close
    file.setAutoRemove(false);
    QString path = file.fileName();
    file.close();
    return path;
}

void cleanupTempResources() {
    // Cleanup temp files created during tests
    // This would be called in test cleanup
}

}

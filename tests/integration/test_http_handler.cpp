#include <QtTest/QtTest>
#include "services/http_handler.h"
#include "helpers/http_test_server.h"

class TestHttpHandler : public QObject {
    Q_OBJECT
private slots:
    void reportsHttpFailures() {
        HttpTestServer server;
        server.status = 404;
        server.responseBody = "missing";
        bool finished = false;
        HttpHandler::Result result = HttpHandler::Result::Success;
        HttpHandler::instance()->get(server.url().toString(), [&](auto status, const QByteArray&) {
            result = status;
            finished = true;
        });
        QTRY_VERIFY(finished);
        QVERIFY(result != HttpHandler::Result::Success);
    }
    void supportsRequestsFromCallbacks() {
        HttpTestServer server;
        server.responseBody = "response";
        int completions = 0;
        const auto url = server.url().toString();
        HttpHandler::instance()->get(url, [&](auto status, const QByteArray& data) {
            QCOMPARE(status, HttpHandler::Result::Success);
            QCOMPARE(data, QByteArray("response"));
            ++completions;
            HttpHandler::instance()->get(url, [&](auto nextStatus, const QByteArray& nextData) {
                QCOMPARE(nextStatus, HttpHandler::Result::Success);
                QCOMPARE(nextData, QByteArray("response"));
                ++completions;
            });
        });
        QTRY_COMPARE(completions, 2);
        QCOMPARE(server.requestCount, 2);
    }
    void destroyedContextSuppressesCallback() {
        HttpTestServer server;
        server.delayMs = 50;
        auto context = std::make_unique<QObject>();
        bool called = false;
        HttpHandler::instance()->get(server.url().toString(), context.get(), [&](auto, const QByteArray&) { called = true; });
        QTRY_COMPARE(server.requestCount, 1);
        context.reset();
        QTest::qWait(100);
        QVERIFY(!called);
    }
};
QTEST_GUILESS_MAIN(TestHttpHandler)
#include "test_http_handler.moc"

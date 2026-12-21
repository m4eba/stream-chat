#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include "core/shared_network.h"
#include "helpers/http_test_server.h"
#include "translation/translation_models.h"

class TestTranslationModels : public QObject {
    Q_OBJECT
    QTemporaryDir m_config;

    static QJsonObject claudeModel(const QString& id, bool answersInJson = true) {
        return {{"id", id}, {"capabilities", QJsonObject{
            {"structured_outputs", QJsonObject{{"supported", answersInJson}}}}}};
    }
    static QByteArray list(const QString& key, const QJsonArray& models) {
        return QJsonDocument(QJsonObject{{key, models}}).toJson();
    }
    static QStringList models(TranslationBackend backend) {
        return SettingsManager::instance()->suggestedTranslationModels(backend);
    }
private slots:
    void initTestCase() { QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path()); }
    void cleanupTestCase() { shutdownSharedNetwork(); }

    void claudeOffersTheNewestOfEachKind() {
        HttpTestServer server;
        server.responseBody = list("data", {claudeModel("claude-fable-6"), claudeModel("claude-sonnet-5-7"),
                                            claudeModel("claude-opus-5-10"), claudeModel("claude-opus-5-9"),
                                            claudeModel("claude-haiku-5-5"), claudeModel("claude-haiku-4-5-20251001"),
                                            claudeModel("claude-poet-7", false)});
        TranslationModels service(nullptr, {}, server.url());
        QSignalSpy updated(&service, &TranslationModels::updated);
        service.update(TranslationBackend::ClaudeApi, " secret ");
        QTRY_COMPARE(updated.count(), 1);
        QVERIFY(server.lastRequest.toLower().contains("x-api-key: secret\r\n"));
        // The first one is the default, so it stays the same kind
        QCOMPARE(models(TranslationBackend::ClaudeApi),
                 QStringList({"claude-opus-5-10", "claude-fable-6", "claude-sonnet-5-7", "claude-haiku-5-5"}));

        server.status = 401;
        service.update(TranslationBackend::ClaudeApi, "wrong");
        QTRY_COMPARE(server.requestCount, 2);
        QTest::qWait(50);
        QCOMPARE(updated.count(), 1);
        QCOMPARE(models(TranslationBackend::ClaudeApi).size(), 4);
    }
    void openAiOffersOnlyModelsForTexts() {
        QJsonArray available;
        for (const char* id : {"gpt-image-2.6-flare", "gpt-6-luna", "gpt-7-luna", "gpt-6.2-sol", "gpt-6.2-cyber",
                               "gpt-7-luna-2027-02-03", "gpt-5.5-pro", "gpt-4-turbo", "whisper-1"})
            available.append(QJsonObject{{"id", id}, {"shutdown_date", QJsonValue()}});
        available.append(QJsonObject{{"id", "gpt-5.4-mini"}, {"shutdown_date", "2027-01-01"}});
        HttpTestServer server;
        server.responseBody = list("data", available);
        TranslationModels service(nullptr, server.url(), {});
        QSignalSpy updated(&service, &TranslationModels::updated);
        service.update(TranslationBackend::OpenAiApi, "secret");
        QTRY_COMPARE(updated.count(), 1);
        QVERIFY(server.lastRequest.toLower().contains("authorization: bearer secret\r\n"));
        QCOMPARE(models(TranslationBackend::OpenAiApi), QStringList({"gpt-7-luna", "gpt-6.2-sol"}));
    }
    void nothingIsAskedWithoutAKey() {
        qunsetenv("ANTHROPIC_API_KEY");
        HttpTestServer server;
        TranslationModels service(nullptr, {}, server.url());
        service.update(TranslationBackend::ClaudeApi, {});
        service.update(TranslationBackend::ClaudeCodeCli, "secret");
        QTest::qWait(50);
        QCOMPARE(server.requestCount, 0);
        qputenv("ANTHROPIC_API_KEY", "from-environment");
        service.update(TranslationBackend::ClaudeApi, {});
        QTRY_COMPARE(server.requestCount, 1);
        QVERIFY(server.lastRequest.toLower().contains("x-api-key: from-environment\r\n"));
    }
};

QTEST_MAIN(TestTranslationModels)
#include "test_translation_models.moc"

#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include "core/shared_network.h"
#include "helpers/http_test_server.h"
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "translation/translation_client.h"
#include "translation/translation_queue.h"
#include "translation_server/api_translators.h"
#include "translation_server/cli_translators.h"

namespace {

const TranslationRequest REQUEST{{"Hola a todos", "good morning"}, {"Antes"}, "English"};

// Answers when told to
class FakeTranslator : public Translator {
public:
    using Translator::Translator;
    void translate(const TranslationRequest& request, Callback callback) override {
        requests.append(request);
        answer = [callback](const TranslationResult& result) { callback(result); };
        answers.append(answer);
    }
    static inline QList<TranslationRequest> requests;
    static inline Callback answer;  // Of the last request
    static inline QList<Callback> answers;
};

TranslationResult translate(Translator& translator, const TranslationRequest& request = REQUEST) {
    TranslationResult result;
    bool done = false;
    translator.translate(request, [&](const TranslationResult& answer) { result = answer; done = true; });
    if (!QTest::qWaitFor([&] { return done; })) result.error = "no answer";
    return result;
}

QByteArray json(const QJsonObject& object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }
const QString ANSWER = R"({"translations": ["Hello everyone", "good morning"]})";
const QStringList EXPECTED = {"Hello everyone", ""};  // The second one already is English

}  // namespace

// The fake agents are shell scripts
#ifdef Q_OS_WIN
#define SKIP_WITHOUT_SHELL() QSKIP("The fake agents are shell scripts")
#else
#define SKIP_WITHOUT_SHELL()
#endif

class TestTranslation : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    QString script(const QString& content) {
        const QString path = m_dir.filePath("agent");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) qFatal("Can't write the script");
        file.write("#!/bin/sh\n" + content.toUtf8());
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }
    static QJsonObject sentBody(const HttpTestServer& server) {
        return QJsonDocument::fromJson(server.lastRequest.mid(server.lastRequest.indexOf("\r\n\r\n") + 4)).object();
    }
    static QByteArray sentHeaders(const HttpTestServer& server) {
        return server.lastRequest.left(server.lastRequest.indexOf("\r\n\r\n")).toLower();
    }
private slots:
    void init() {
        FakeTranslator::requests.clear();
        FakeTranslator::answers.clear();
        FakeTranslator::answer = nullptr;
    }
    void cleanup() { TranslationClient::shutdown(); }
    void cleanupTestCase() { shutdownSharedNetwork(); }

    void openAi() {
        HttpTestServer server;
        const QJsonObject text{{"type", "output_text"}, {"text", ANSWER}};
        server.responseBody = json({{"output", QJsonArray{
            QJsonObject{{"type", "reasoning"}},
            QJsonObject{{"type", "message"}, {"content", QJsonArray{text}}}}},
            {"usage", QJsonObject{{"output_tokens", 12}}}});
        OpenAiTranslator translator("secret", "gpt-6-luna", nullptr, server.url());
        const auto result = translate(translator);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, EXPECTED);
        QCOMPARE(result.tokens, 12);
        QVERIFY(sentHeaders(server).contains("authorization: bearer secret"));
        const QJsonObject body = sentBody(server);
        QCOMPARE(body["model"].toString(), QString("gpt-6-luna"));
        QVERIFY(body["instructions"].toString().contains("English"));
        const QJsonObject input = QJsonDocument::fromJson(body["input"].toString().toUtf8()).object();
        QCOMPARE(input["texts"].toArray().size(), 2);
        QCOMPARE(input["context"].toArray().first().toString(), QString("Antes"));
    }
    void claude() {
        HttpTestServer server;
        server.responseBody = json({{"stop_reason", "end_turn"}, {"content", QJsonArray{
            QJsonObject{{"type", "thinking"}, {"thinking", ""}},
            QJsonObject{{"type", "text"}, {"text", ANSWER}}}}});
        ClaudeTranslator translator("secret", "claude-opus-5-6", nullptr, server.url());
        const auto result = translate(translator);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, EXPECTED);
        QVERIFY(sentHeaders(server).contains("x-api-key: secret"));
        QVERIFY(sentHeaders(server).contains("anthropic-version:"));
        QCOMPARE(sentBody(server)["fallbacks"].toString(), QString("default"));

        for (const char* model : {"claude-sonnet-5-6", "claude-opus-6", "claude-sonnet-10-1", "claude-opus-4-8"}) {
            ClaudeTranslator other("secret", model, nullptr, server.url());
            QCOMPARE(translate(other).translations, EXPECTED);
            QCOMPARE(sentBody(server).contains("fallbacks"), qstrcmp(model, "claude-opus-4-8") != 0);
        }
    }
    void aClaudeRefusalIsAnError() {
        HttpTestServer server;
        server.responseBody = json({{"stop_reason", "refusal"}, {"content", QJsonArray()}});
        ClaudeTranslator translator("secret", "claude-haiku-5-5", nullptr, server.url());
        QVERIFY(translate(translator).error.contains("declined"));
        QVERIFY(!sentBody(server).contains("fallbacks"));  // Not supported by this model
    }
    void httpErrorsShowTheServersMessage() {
        HttpTestServer server;
        server.status = 401;
        server.responseBody = json({{"error", QJsonObject{{"message", "Wrong key"}}}});
        OpenAiTranslator translator("secret", "gpt-6-luna", nullptr, server.url());
        QCOMPARE(translate(translator).error, QString("OpenAI: Wrong key"));
    }
    void aMissingKeyIsReportedWithoutARequest() {
        HttpTestServer server;
        ClaudeTranslator translator("", "claude-opus-5-6", nullptr, server.url());
        QVERIFY(translate(translator).error.contains("API key"));
        QCOMPARE(server.requestCount, 0);
    }
    void claudeCode() {
        SKIP_WITHOUT_SHELL();
        const QString input = m_dir.filePath("input");
        ClaudeCodeTranslator translator("claude-opus-5-6", nullptr, script(
            "cat > '" + input + "'\necho '{\"is_error\": false, \"usage\": {\"output_tokens\": 12}, "
            "\"structured_output\": " + ANSWER + "}'\n"));
        const auto result = translate(translator);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, EXPECTED);
        QCOMPARE(result.tokens, 12);
        QFile file(input);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("Hola a todos"));
    }
    void codex() {
        SKIP_WITHOUT_SHELL();
        CodexCliTranslator translator("gpt-6-luna", nullptr, script(
            "while [ $# -gt 1 ]; do [ \"$1\" = --output-last-message ] && out=$2; shift; done\n"
            "cat > /dev/null\necho '" + ANSWER + "' > \"$out\"\n"));
        const auto result = translate(translator);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, EXPECTED);
    }
    void failingAgentsAreReported() {
        ClaudeCodeTranslator missing("claude-opus-5-6", nullptr, "streamchat-no-such-program");
        QVERIFY(translate(missing).error.contains("not installed"));
        SKIP_WITHOUT_SHELL();
        CodexCliTranslator failing("gpt-6-luna", nullptr, script("cat > /dev/null\necho 'Not signed in' >&2\nexit 1\n"));
        QCOMPARE(translate(failing).error, QString("Codex: Not signed in"));
    }

    void servicesAreUsedByTheServer() {
        qputenv("STREAMCHAT_TRANSLATION_SERVER", TRANSLATION_SERVER);
        qunsetenv("OPENAI_API_KEY");
        const ModelStats& stats = TranslationClient::instance()->server().stats();
        auto* settings = SettingsManager::instance();
        settings->setTranslationBackend(TranslationBackend::OpenAiApi);
        ServerTranslator first(TranslationClient::instance(), nullptr);
        QVERIFY(translate(first).error.contains("API key"));
        QVERIFY(stats.problem.contains("API key"));
        QCOMPARE(stats.device(), "OpenAI API");

        SKIP_WITHOUT_SHELL();
        QDir().mkpath(m_dir.filePath("bin"));
        const QString program = m_dir.filePath("bin/claude");
        QVERIFY(QFile::rename(script("cat > /dev/null\necho '{\"structured_output\": " + ANSWER + "}'\n"), program));
        qputenv("PATH", m_dir.filePath("bin").toUtf8() + ":" + qgetenv("PATH"));
        settings->setTranslationBackend(TranslationBackend::ClaudeCodeCli);  // Needs another server
        ServerTranslator second(TranslationClient::instance(), nullptr);
        const auto result = translate(second);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, EXPECTED);
        QCOMPARE(stats.device(), "Claude Code");
        QCOMPARE(stats.results, 2);
        QVERIFY(stats.problem.isEmpty());

        // Without the app the server stops what it runs, which would cost something
        const QString started = m_dir.filePath("started"), finished = m_dir.filePath("finished");
        QFile::remove(program);
        QVERIFY(QFile::rename(script("touch '" + started + "'\nsleep 1\ntouch '" + finished + "'\n"),
                              program));
        ServerTranslator third(TranslationClient::instance(), nullptr);
        third.translate(REQUEST, [](const TranslationResult&) {});
        QTRY_VERIFY(QFile::exists(started));
        TranslationClient::shutdown();
        QTest::qWait(1500);
        QVERIFY(!QFile::exists(finished));
    }
    void theLocalModelIsStartedWhenItIsNeeded() {
        qputenv("STREAMCHAT_TRANSLATION_SERVER", FAKE_MODEL_SERVER);
        SettingsManager::instance()->setTranslationBackend(TranslationBackend::Local);
        QFile::remove(LocalModel::translation().path());
        ServerTranslator first(TranslationClient::instance(), nullptr);
        QVERIFY(translate(first).error.contains("translation model isn't downloaded"));

        QDir().mkpath(QFileInfo(LocalModel::translation().path()).path());
        QFile model(LocalModel::translation().path());
        QVERIFY(model.open(QIODevice::WriteOnly));
        TranslationClient::shutdown();  // Would wait before it tries again
        ServerTranslator second(TranslationClient::instance(), nullptr);
        auto cancelled = std::make_unique<ServerTranslator>(TranslationClient::instance(), nullptr);
        bool answered = false;
        cancelled->translate(REQUEST, [&](const TranslationResult&) { answered = true; });
        cancelled.reset();
        const auto result = translate(second);
        QCOMPARE(result.error, QString());
        QCOMPARE(result.translations, QStringList({"English: Hola a todos", "English: good morning"}));
        QVERIFY(!answered);
    }

    void textsThatArriveDuringARequestAreSentTogether() {
        TranslationQueue queue({0, 2, 10, 1}, nullptr, [](QObject* parent) { return new FakeTranslator(parent); });
        QSignalSpy translated(&queue, &TranslationQueue::translated);
        queue.add("1", "uno");
        QTRY_COMPARE(FakeTranslator::requests.size(), 1);
        queue.add("2", "dos");
        queue.add("3", "tres");
        queue.add("4", "cuatro");
        FakeTranslator::answer({{"one"}, {}});
        QCOMPARE(translated.takeFirst().first(2), QVariantList({"1", "one"}));
        QTRY_COMPARE(FakeTranslator::requests.size(), 2);
        QCOMPARE(FakeTranslator::requests[1].texts, QStringList({"dos", "tres"}));
        QCOMPARE(FakeTranslator::requests[1].context, QStringList({"uno"}));
        QCOMPARE(FakeTranslator::requests[1].contextTranslations, QStringList({"one"}));
        FakeTranslator::answer({{"two", "three"}, {}});
        QTRY_COMPARE(FakeTranslator::requests.size(), 3);
        QCOMPARE(FakeTranslator::requests[2].texts, QStringList({"cuatro"}));
        QCOMPARE(FakeTranslator::requests[2].context, QStringList({"tres"}));
        QCOMPARE(FakeTranslator::requests[2].contextTranslations, QStringList({"three"}));
        QCOMPARE(translated.count(), 2);
    }
    void fullBatchesAreSentAtTheSameTime() {
        TranslationQueue queue({0, 2, 10, 0, 2}, nullptr, [](QObject* parent) { return new FakeTranslator(parent); });
        QSignalSpy translated(&queue, &TranslationQueue::translated);
        QSignalSpy failed(&queue, &TranslationQueue::failed);
        queue.add("1", "uno");
        QTRY_COMPARE(FakeTranslator::requests.size(), 1);
        queue.add("2", "dos");
        QTest::qWait(50);
        QCOMPARE(FakeTranslator::requests.size(), 1);  // Not for a single text
        queue.add("3", "tres");
        QTRY_COMPARE(FakeTranslator::requests.size(), 2);
        QCOMPARE(FakeTranslator::requests[1].texts, QStringList({"dos", "tres"}));
        queue.add("4", "cuatro");
        queue.add("5", "cinco");
        QTest::qWait(50);
        QCOMPARE(FakeTranslator::requests.size(), 2);  // Not more than two

        FakeTranslator::answers[1]({{"two", "three"}, {}});
        QCOMPARE(translated.count(), 2);
        QTRY_COMPARE(FakeTranslator::requests.size(), 3);
        QCOMPARE(FakeTranslator::requests[2].texts, QStringList({"cuatro", "cinco"}));

        // After an error, the next one waits even if the batch is full
        queue.add("6", "seis");
        queue.add("7", "siete");
        FakeTranslator::answers[0]({{}, "Too many requests"});
        QCOMPARE(failed.count(), 1);
        QTest::qWait(50);
        QCOMPARE(FakeTranslator::requests.size(), 3);
        FakeTranslator::answers[2]({{"four", "five"}, {}});  // Was sent before the error
        QTest::qWait(50);
        QCOMPARE(FakeTranslator::requests.size(), 3);
        SettingsManager::instance()->setTranslationLanguage("English");
        QTRY_COMPARE(FakeTranslator::requests.size(), 4);
    }
    void tooManyWaitingTextsFail() {
        TranslationQueue queue({0, 10, 2, 0}, nullptr, [](QObject* parent) { return new FakeTranslator(parent); });
        QSignalSpy failed(&queue, &TranslationQueue::failed);
        for (const char* id : {"1", "2", "3"}) queue.add(id, "texto");
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed[0][0].toStringList(), QStringList({"1"}));
    }
    void aFailedRequestDelaysTheNextUntilTheSettingsChange() {
        TranslationQueue queue({0, 10, 10, 0}, nullptr, [](QObject* parent) { return new FakeTranslator(parent); });
        QSignalSpy failed(&queue, &TranslationQueue::failed);
        queue.add("1", "uno");
        QTRY_COMPARE(FakeTranslator::requests.size(), 1);
        FakeTranslator::answer({{}, "Wrong key"});
        QCOMPARE(failed[0][1].toString(), QString("Wrong key"));
        queue.add("2", "dos");
        QTest::qWait(100);
        QCOMPARE(FakeTranslator::requests.size(), 1);
        SettingsManager::instance()->setTranslationLanguage("English");
        QTRY_COMPARE(FakeTranslator::requests.size(), 2);
    }
};

QTEST_GUILESS_MAIN(TestTranslation)
#include "test_translation.moc"

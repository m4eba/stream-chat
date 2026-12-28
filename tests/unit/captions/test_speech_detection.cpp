#include <QtTest>
#include "whisper/speech_detection.h"
#include "whisper/speech_segmenter.h"

class TestSpeechDetection : public QObject {
    Q_OBJECT

    static constexpr int SECOND = 31;  // Windows

    // Returns the last probability
    static float add(SpeechDetection& detection, int windows, float loudness, float detected) {
        const std::vector<float> window(SpeechSegmenter::WINDOW_SIZE, loudness);
        float result = 0;
        for (int i = 0; i < windows; ++i) result = detection.add(window.data(), detected);
        return result;
    }
    // Windows until the next check, at most the limit
    static int waitForCheck(SpeechDetection& detection, int limit) {
        for (int i = 0; i < limit; ++i) {
            if (detection.wantsCheck()) return i;
            add(detection, 1, 0.1f, 0);
        }
        return limit;
    }
private slots:
    void detectedSpeechNeedsNoChecks() {
        SpeechDetection detection;
        for (int i = 0; i < 60; ++i) {
            QCOMPARE(add(detection, SECOND, 0.1f, 0.9f), 0.9f);
            QCOMPARE(add(detection, SECOND, 0.1f, 0.1f), 0.1f);
            QVERIFY(!detection.wantsCheck());
        }
    }
    void itTellsWhatTheModelHears() {
        SpeechDetection detection;
        add(detection, 5 * SECOND, 0.1f, 0.9f);
        QVERIFY(!detection.speechShare());  // Not enough yet
        add(detection, 15 * SECOND, 0.1f, 0);
        QCOMPARE(detection.speechShare().value(), 0.25f);
        detection.checked(true, 0.1f);
        detection.checked(false, 0.1f);
        QCOMPARE(detection.tried(), 2);
        QCOMPARE(detection.understood(), 1);
    }
    void silenceNeedsNoChecks() {
        SpeechDetection detection;
        add(detection, 60 * SECOND, 0.0001f, 0);
        QVERIFY(!detection.wantsCheck());
    }
    void theModelIsIgnoredWhenItMissesSpeech() {
        SpeechDetection detection;
        for (const bool understood : {true, false, false, false, true, false}) {
            QVERIFY(waitForCheck(detection, 20 * SECOND) < 20 * SECOND);
            detection.checked(understood, 0.1f);
            QVERIFY(!detection.ignoresModel());
        }
        waitForCheck(detection, 20 * SECOND);
        detection.checked(true, 0.1f);
        QVERIFY(detection.ignoresModel());
        QVERIFY(!detection.wantsCheck());
        QVERIFY(add(detection, 1, 0.1f, 0) >= 0.5f);
        QCOMPARE(add(detection, 1, 0.0001f, 0), 0.0f);  // Silence stays silence
    }
    void checksOfMusicBecomeRare() {
        SpeechDetection detection;
        int checks = 0;
        for (int waited = 0; waited < 300 * SECOND; ++checks) {
            waited += waitForCheck(detection, 300 * SECOND);
            detection.checked(false, 0.1f);
        }
        QVERIFY2(checks >= 15 && checks <= 22, qPrintable(QString::number(checks)));
        QVERIFY(!detection.ignoresModel());
    }
    void slowComputersKeepUsingTheModel() {
        SpeechDetection detection;
        int checks = 0;
        for (int waited = 0; waited < 600 * SECOND; ++checks) {
            waited += waitForCheck(detection, 600 * SECOND);
            detection.checked(true, 2);  // 10 s
        }
        QVERIFY2(checks <= 7, qPrintable(QString::number(checks)));
        QVERIFY(!detection.ignoresModel());
        QVERIFY(detection.isTooSlow());
        QCOMPARE(detection.understood(), detection.tried());

        // The computer was only busy with something else
        waitForCheck(detection, 600 * SECOND);
        detection.checked(true, 0.2f);
        QVERIFY(!detection.isTooSlow());
        QVERIFY(detection.ignoresModel());
    }
    void theModelIsUsedAgainWhenItHearsSomebody() {
        SpeechDetection detection;
        detection.setMode(SpeechDetection::Mode::Automatic, true);
        QVERIFY(detection.ignoresModel());
        add(detection, 20 * SECOND, 0.1f, 0);
        QVERIFY(detection.ignoresModel());
        add(detection, 20 * SECOND, 0.1f, 0.9f);
        QVERIFY(!detection.ignoresModel());
    }
    void theModelIsUsedAgainWhenNothingIsUnderstood() {
        SpeechDetection detection;
        detection.setMode(SpeechDetection::Mode::Automatic, true);
        detection.recognized(true);
        for (int i = 0; i < 11; ++i) detection.recognized(false);
        QVERIFY(detection.ignoresModel());
        detection.recognized(false);
        QVERIFY(!detection.ignoresModel());
    }
    void theModelIsUsedAgainWhenRecognizingIsTooSlow() {
        SpeechDetection detection;
        detection.setMode(SpeechDetection::Mode::Automatic, true);
        detection.skipped();
        QVERIFY(!detection.ignoresModel() && detection.isTooSlow());
        QVERIFY(waitForCheck(detection, 400 * SECOND) > 290 * SECOND);

        detection.setMode(SpeechDetection::Mode::Off);
        detection.skipped();
        QVERIFY(detection.ignoresModel());
    }
    void aChosenModeStays() {
        SpeechDetection detection;
        detection.setMode(SpeechDetection::Mode::On, true);
        add(detection, 60 * SECOND, 0.1f, 0);
        QVERIFY(!detection.ignoresModel() && !detection.wantsCheck());
        detection.setMode(SpeechDetection::Mode::Off);
        add(detection, 60 * SECOND, 0.1f, 0.9f);
        for (int i = 0; i < 20; ++i) detection.recognized(false);
        QVERIFY(detection.ignoresModel());
    }
    void phrasesAreCutWhereItIsQuiet() {
        SpeechDetection detection;
        detection.setMode(SpeechDetection::Mode::Off);
        add(detection, 10 * SECOND, 0.01f, 0);
        const float loud = add(detection, 10, 0.1f, 0);
        QVERIFY(loud > add(detection, 1, 0.02f, 0));
    }
    void madeUpText_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("madeUp");
        QTest::newRow("music") << "you" << true;
        QTest::newRow("subtitles") << "Thank you for watching!" << true;
        QTest::newRow("Japanese subtitles") << QString::fromUtf8("ご視聴ありがとうございました") << true;
        QTest::newRow("a sound") << QString::fromUtf8("ん") << true;
        QTest::newRow("repeated word") << "No, no, no, no, no, no, no" << true;
        QTest::newRow("repeated sentence") << "I can see it now. I can see it now. I can see it now." << true;
        QTest::newRow("said twice") << "How are you? How are you?" << false;
        QTest::newRow("sentence") << "So you have to remember it" << false;
        QTest::newRow("Japanese") << QString::fromUtf8("勉強するだけじゃなくて覚えないと") << false;
    }
    void madeUpText() {
        QFETCH(QString, text);
        QFETCH(bool, madeUp);
        QCOMPARE(looksMadeUp(text), madeUp);
    }
};

QTEST_GUILESS_MAIN(TestSpeechDetection)
#include "test_speech_detection.moc"

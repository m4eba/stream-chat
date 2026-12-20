#include <QtTest>
#include "captions/speaker_turns.h"

class TestSpeakerTurns : public QObject {
    Q_OBJECT
    // "speaker: text" of each, with its times
    static QStringList shown(const QList<RecognizedText>& texts) {
        QStringList list;
        for (const auto& text : texts)
            list.append(QString("%1: %2 %3-%4").arg(text.speaker).arg(text.text).arg(text.start).arg(text.end));
        return list;
    }
    static RecognizedText text() {
        return {"Can I call you? There you go. Bye.", "en", 1000, 4000, {{15, 2000}, {14, 3000}, {5, 3900}}};
    }
private slots:
    void textsAreSplitWhereTheSpeakerChanges() {
        SpeakerTurns turns;
        turns.add({{2, 900, 2100}, {0, 2000, 4100}}, 5000);
        QCOMPARE(shown(turns.split(text())),
                 QStringList({"2: Can I call you? 1000-2000", "0: There you go. Bye. 2000-4000"}));
        turns.clear();
        QCOMPARE(shown(turns.split(text())), QStringList({"-1: Can I call you? There you go. Bye. 1000-4000"}));
    }
    void aSentenceNobodyWasHeardInStaysWithItsNeighbor() {
        SpeakerTurns turns;
        turns.add({{1, 3100, 3800}}, 5000);
        QCOMPARE(shown(turns.split(text())), QStringList({"1: Can I call you? There you go. Bye. 1000-4000"}));
        turns.add({{0, 1000, 1400}}, 5000);
        QCOMPARE(shown(turns.split(text())),
                 QStringList({"0: Can I call you? 1000-2000", "1: There you go. Bye. 2000-4000"}));
    }
    void textsWithoutSentencesHaveOneSpeaker() {
        SpeakerTurns turns;
        turns.add({{0, 1000, 1500}, {3, 1500, 4000}}, 5000);
        RecognizedText whole = text();
        whole.sentences.clear();
        QCOMPARE(shown(turns.split(whole)), QStringList({"3: Can I call you? There you go. Bye. 1000-4000"}));
    }
    void partsNeverStartAtTheSameTime() {
        SpeakerTurns turns;
        turns.add({{0, 500, 1000}, {1, 1000, 4000}}, 5000);
        RecognizedText broken = text();
        broken.sentences[0].end = 0;
        const auto parts = turns.split(broken);
        for (int i = 1; i < parts.size(); ++i) QVERIFY(parts[i].start > parts[i - 1].start);
    }
    void turnsContinueWhileSomebodySpeaks() {
        SpeakerTurns turns;
        QVERIFY(turns.knowsUntil(99000));  // The server doesn't tell
        turns.add({}, 0);
        QVERIFY(!turns.knowsUntil(1));
        turns.add({{0, 0, 1000}}, 1000);
        turns.add({{0, 0, 1700}, {1, 1500, 3000}}, 3000);
        QVERIFY(turns.knowsUntil(3000) && !turns.knowsUntil(3001));
        QCOMPARE(turns.speakerBetween(1000, 1600), 0);
        QCOMPARE(turns.speakerBetween(1600, 2500), 1);
        QCOMPARE(turns.speakerBetween(3300, 3400), 1);   // The nearest
        QCOMPARE(turns.speakerBetween(4000, 5000), -1);
        turns.add({}, 100000);
        QCOMPARE(turns.speakerBetween(1600, 2500), -1);  // Forgotten
    }
};

QTEST_APPLESS_MAIN(TestSpeakerTurns)
#include "test_speaker_turns.moc"

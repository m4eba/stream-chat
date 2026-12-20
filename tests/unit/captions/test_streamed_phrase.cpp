#include <QtTest>
#include "whisper/streamed_phrase.h"

class TestStreamedPhrase : public QObject {
    Q_OBJECT
private slots:
    void aMarkEndsASentenceAndTellsItsLanguage() {
        StreamedPhrase phrase;
        QVERIFY(phrase.add("Hallo zu", {}, 11).isEmpty());
        QCOMPARE(phrase.current().text, QString("Hallo zu"));
        const auto finished = phrase.add("sammen. <de-DE> Und", {{10.2, 10.8}, {10.9, 12.1}}, 12.5);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished[0].text, QString("Hallo zusammen."));
        QCOMPARE(finished[0].language, QByteArray("de"));
        QCOMPARE(finished[0].start, 10.2);
        QCOMPARE(finished[0].end, 12.1);
        QCOMPARE(phrase.current().text, QString("Und"));
    }
    void shortSentencesAreJoined() {
        StreamedPhrase phrase;
        QVERIFY(phrase.add("Ja. <de-DE>", {{1.0, 1.3}}, 1.5).isEmpty());
        const auto finished = phrase.add(" Das stimmt. <de-DE>", {{1.5, 2.0}, {2.1, 3.0}}, 3.2);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished[0].text, QString("Ja. Das stimmt."));
        QCOMPARE(finished[0].sentences.size(), 2);
        QCOMPARE(finished[0].sentences[0].length, 3);
        QCOMPARE(finished[0].sentences[0].end, 1.3);
        QCOMPARE(finished[0].sentences[1].length, 12);
        QCOMPARE(finished[0].sentences[1].end, 3.0);
    }
    void aPauseEndsAPhraseWithoutPunctuation() {
        StreamedPhrase phrase;
        QVERIFY(phrase.add("und dann", {{1.0, 1.2}, {1.3, 1.6}}, 2).isEmpty());
        QVERIFY(phrase.add("", {}, 2.5).isEmpty());
        const auto finished = phrase.add("", {}, 3);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished[0].text, QString("und dann"));
        QVERIFY(phrase.current().text.isEmpty());
        QVERIFY(phrase.add("", {}, 10).isEmpty());
    }
    void punctuationAfterThePauseIsLeftOut() {
        StreamedPhrase phrase;
        phrase.add("Das war nicht so", {{1.0, 1.1}, {1.1, 1.3}, {1.3, 1.5}, {1.6, 1.8}}, 2);
        QCOMPARE(phrase.add("", {}, 3).size(), 1);
        QVERIFY(phrase.add(". <de-DE>", {}, 3.3).isEmpty());
        QVERIFY(phrase.current().text.isEmpty());
        phrase.add(" Aber", {{3.5, 3.8}}, 4);
        QCOMPARE(phrase.current().text, QString("Aber"));
        QCOMPARE(phrase.current().start, 3.5);
    }
    void longPhrasesAreCutBetweenWords() {
        StreamedPhrase phrase;
        QList<StreamedPhrase::Phrase> finished;
        QString text;
        for (int i = 0; i < 40; ++i) {
            const QString word = QString(" wort%1").arg(i);
            text += word;
            const double time = i * 0.5;
            finished += phrase.add(word, {{time, time + 0.4}}, time + 0.5);
        }
        finished += phrase.add("", {}, 25);
        QVERIFY(finished.size() >= 3);
        QString together;
        double end = 0;
        for (const auto& part : finished) {
            together += ' ' + part.text;
            QVERIFY(part.end - part.start < 8 && part.start >= end);
            end = part.end;
        }
        QCOMPARE(together, text);
    }
    void timesThatComeLaterBelongToTheFinishedPhrase() {
        StreamedPhrase phrase;
        phrase.add("eins zwei", {}, 2);
        QCOMPARE(phrase.add(" drei. <de-DE> vier", {{1.6, 2.0}}, 4).size(), 1);
        phrase.add(" fünf", {{2.1, 2.4}, {2.5, 3.2}, {3.6, 3.9}}, 4.5);
        QCOMPARE(phrase.current().start, 3.6);
    }
};

QTEST_GUILESS_MAIN(TestStreamedPhrase)
#include "test_streamed_phrase.moc"

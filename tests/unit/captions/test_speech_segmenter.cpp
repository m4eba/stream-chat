#include <QtTest>
#include "whisper/speech_segmenter.h"

class TestSpeechSegmenter : public QObject {
    Q_OBJECT

    static constexpr int WINDOW = SpeechSegmenter::WINDOW_SIZE;

    static QList<SpeechSegmenter::Phrase> add(SpeechSegmenter& segmenter, int windows, float probability) {
        const std::vector<float> window(WINDOW, probability);
        QList<SpeechSegmenter::Phrase> phrases;
        for (int i = 0; i < windows; ++i)
            if (auto phrase = segmenter.add(window.data(), probability)) phrases.append(*phrase);
        return phrases;
    }
private slots:
    void aPauseEndsAPhrase() {
        SpeechSegmenter segmenter;
        QVERIFY(add(segmenter, 100, 0).isEmpty());
        QVERIFY(add(segmenter, 40, 1).isEmpty());
        const auto phrases = add(segmenter, 60, 0);
        QCOMPARE(phrases.size(), 1);
        // Starts a little before the speech, so that its first sound isn't cut off
        QVERIFY(phrases[0].start < 100 * WINDOW && phrases[0].start >= 85 * WINDOW);
        QVERIFY(int(phrases[0].samples.size()) >= 50 * WINDOW);
    }
    void theUnfinishedPhraseIsAvailable() {
        SpeechSegmenter segmenter;
        add(segmenter, 20, 0);
        add(segmenter, 3, 1);
        QVERIFY(segmenter.unfinished().empty());  // May be just a noise
        add(segmenter, 37, 1);
        QCOMPARE(int(segmenter.unfinished().size()), 50 * WINDOW);
        QCOMPARE(segmenter.position(), qint64(60 * WINDOW));
        QCOMPARE(add(segmenter, 40, 0).size(), 1);
        QVERIFY(segmenter.unfinished().empty());
    }
    void shortNoisesAreIgnored() {
        SpeechSegmenter segmenter;
        for (int i = 0; i < 5; ++i) {
            QVERIFY(add(segmenter, 3, 1).isEmpty());
            QVERIFY(add(segmenter, 40, 0).isEmpty());
        }
    }
    void speechWithoutPausesIsSplitWithoutLosingAnything() {
        SpeechSegmenter segmenter;
        QList<SpeechSegmenter::Phrase> phrases;
        for (int i = 0; i < 10; ++i) {
            phrases += add(segmenter, 49, 1);
            phrases += add(segmenter, 1, 0.6f);  // A quieter moment
        }
        phrases += add(segmenter, 40, 0);
        QVERIFY(phrases.size() >= 2);
        qint64 position = 0;
        for (const auto& phrase : phrases) {
            QCOMPARE(phrase.start, position);
            QVERIFY(phrase.samples.size() <= 7 * 16000);
            position += qint64(phrase.samples.size());
        }
        QVERIFY(position >= 500 * WINDOW);
        QCOMPARE(phrases[0].samples.back(), 0.6f);
    }
    void aFinishedSentenceIsCutOff() {
        SpeechSegmenter segmenter;
        add(segmenter, 60, 1);
        add(segmenter, 1, 0.6f);
        add(segmenter, 40, 1);
        const auto sentence = segmenter.cut(57 * WINDOW);  // The quietest moment is near it
        QCOMPARE(sentence.start, qint64(0));
        QCOMPARE(sentence.samples.back(), 0.6f);
        const int length = int(sentence.samples.size());
        QCOMPARE(length + int(segmenter.unfinished().size()), 101 * WINDOW);
        const auto rest = add(segmenter, 40, 0);
        QCOMPARE(rest.size(), 1);
        QCOMPARE(rest[0].start, qint64(length));
    }
    void skippedAudioMovesThePosition() {
        SpeechSegmenter segmenter;
        add(segmenter, 20, 1);
        segmenter.skip(16000);
        QVERIFY(add(segmenter, 40, 0).isEmpty());
        add(segmenter, 20, 1);
        const auto phrases = add(segmenter, 20, 0);
        QCOMPARE(phrases.size(), 1);
        QCOMPARE(phrases[0].start, qint64(50 * WINDOW + 16000));
    }
};

QTEST_GUILESS_MAIN(TestSpeechSegmenter)
#include "test_speech_segmenter.moc"

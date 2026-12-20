#ifndef SPEAKER_TURNS_H
#define SPEAKER_TURNS_H

#include <QList>
#include <QString>

// What the speech recognition server heard. Times are milliseconds in the sent audio
struct RecognizedText {
    struct Sentence {
        int length = 0;  // Characters in the text
        qint64 end = 0;
    };

    QString text;
    QString language;  // Code
    qint64 start = 0;
    qint64 end = 0;
    QList<Sentence> sentences;
    bool finished = true;  // Otherwise somebody is still saying it
    int certain = 0;       // Then: characters that stayed the same
    int speaker = -1;      // Counted from 0, -1 if unknown
};

// Who spoke when in a stream
class SpeakerTurns {
public:
    struct Turn {
        int speaker = 0;
        qint64 start = 0;
        qint64 end = 0;
    };

    // Turns may come again with another end. Until: everybody who spoke before is known
    void add(const QList<Turn>& turns, qint64 until);
    void clear() { *this = {}; }

    // Always true if the server doesn't tell speakers apart
    bool knowsUntil(qint64 time) const { return m_until < 0 || time <= m_until; }
    int speakerBetween(qint64 start, qint64 end) const;
    // One text for each speaker. Sentences are kept whole
    QList<RecognizedText> split(const RecognizedText& text) const;

private:
    static constexpr qint64 KEPT = 60 * 1000;
    static constexpr qint64 MAX_DISTANCE = 500;  // To the nearest turn, if nobody spoke

    QList<Turn> m_turns;
    qint64 m_until = -1;
};

#endif // SPEAKER_TURNS_H

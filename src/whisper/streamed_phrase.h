#ifndef STREAMED_PHRASE_H
#define STREAMED_PHRASE_H

#include <QByteArray>
#include <QList>
#include <QString>

/**
 * Cuts text that arrives word by word into phrases: at the ends of sentences,
 * at pauses, and where possible before they get too long. Times are seconds in
 * the stream.
 */
class StreamedPhrase {
public:
    struct Word {
        double start = 0;
        double end = 0;
    };
    struct Sentence {
        int length = 0;  // Characters in the phrase
        double end = 0;
    };
    struct Phrase {
        QString text;
        QByteArray language;  // Code, empty if it isn't known
        double start = 0;
        double end = 0;
        QList<Sentence> sentences;
    };

    // Text: what is new, as it comes from the model. May be empty and end within a word; <de-DE> marks
    // the end and the language of a sentence. Words: the times of the next words, which come later than
    // their text. Position: the end of the audio until now
    QList<Phrase> add(const QString& text, const QList<Word>& words, double position);
    // What isn't finished yet. Without text if there is nothing
    Phrase current() const { return firstPart(int(m_text.size())); }

private:
    void removeLatePunctuation();
    int nextEnd() const;
    Phrase firstPart(int length) const;
    Phrase take(int length);

    static constexpr double MIN_SENTENCE = 1.5;  // Shorter ones are joined with the next
    static constexpr double PAUSE = 0.9;
    static constexpr double MAX_PHRASE = 7.0;
    static constexpr double DELAY = 0.4;         // Between speech and its text

    QString m_text;
    QList<Word> m_words;      // Of the words in m_text, as far as they are known
    int m_finishedWords = 0;  // Words of finished phrases whose times didn't come yet
    QByteArray m_language;
    double m_start = 0;       // About, until the first word is known
    double m_changed = 0;
    double m_position = 0;
};

#endif // STREAMED_PHRASE_H

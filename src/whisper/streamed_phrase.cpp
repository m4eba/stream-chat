#include "streamed_phrase.h"
#include <QRegularExpression>
#include <algorithm>

QList<StreamedPhrase::Phrase> StreamedPhrase::add(const QString& text, const QList<Word>& words, double position)
{
    const int known = std::min(m_finishedWords, int(words.size()));
    m_finishedWords -= known;
    m_words += words.mid(known);

    m_position = position;
    if (!text.isEmpty()) {
        if (m_text.trimmed().isEmpty()) m_start = position - DELAY;
        m_changed = position;
        m_text += text;
    }

    static const QRegularExpression mark(R"(\s*<([a-z]{2,3})-[A-Z]{2}>)");
    for (QRegularExpressionMatch match = mark.match(m_text); match.hasMatch(); match = mark.match(m_text)) {
        m_language = match.captured(1).toUtf8();
        m_text.replace(match.capturedStart(), match.capturedLength(), "\n");
    }

    QList<Phrase> finished;
    removeLatePunctuation();
    for (int end = nextEnd(); end > 0; end = nextEnd()) {
        finished.append(take(end));
        removeLatePunctuation();
    }
    return finished;
}

// It belongs to a phrase that already ended at a pause
void StreamedPhrase::removeLatePunctuation()
{
    static const QRegularExpression punctuation(R"(^[\s.,;:!?…。，、！？]+)");
    m_text.remove(punctuation);
}

// Length of the first phrase in m_text, 0 if there is no finished one
int StreamedPhrase::nextEnd() const
{
    static const QRegularExpression sentence(R"([.?!。？！]["”»')]?(?=\s)|(?<=\S)(?=\n))");
    auto sentences = sentence.globalMatch(m_text);
    while (sentences.hasNext()) {
        const int end = int(sentences.next().capturedEnd());
        const Phrase phrase = firstPart(end);
        if (phrase.end - phrase.start >= MIN_SENTENCE) return end;
    }

    const Phrase phrase = current();
    if (phrase.text.isEmpty()) return 0;
    if (m_position - m_changed >= PAUSE) return int(m_text.size());
    if (phrase.end - phrase.start < MAX_PHRASE) return 0;
    static const QRegularExpression comma(R"([,;:、，]\s)");
    const int lastComma = int(m_text.lastIndexOf(comma));
    if (lastComma > m_text.size() / 2) return lastComma + 1;
    static const QRegularExpression space(R"(\s\S)");
    return std::max(0, int(m_text.lastIndexOf(space)));  // The last word may be incomplete
}

StreamedPhrase::Phrase StreamedPhrase::firstPart(int length) const
{
    Phrase phrase{m_text.left(length).simplified(), m_language, m_start, m_changed - DELAY};
    if (phrase.text.isEmpty()) return phrase;
    const int words = int(phrase.text.count(' ')) + 1;
    if (!m_words.isEmpty()) phrase.start = m_words.first().start;
    if (words <= m_words.size()) phrase.end = m_words[words - 1].end;
    phrase.end = std::max(phrase.start, phrase.end);

    static const QRegularExpression sentence(R"([.?!。？！]["”»')]?(?=\s|$))");
    int begin = 0;
    for (auto ends = sentence.globalMatch(phrase.text); ends.hasNext();) {
        const int end = int(ends.next().capturedEnd());
        const int last = int(phrase.text.left(end).count(' '));
        if (end == phrase.text.size()) break;
        phrase.sentences.append({end - begin, last < m_words.size() ? m_words[last].end : phrase.end});
        begin = end;
    }
    phrase.sentences.append({int(phrase.text.size()) - begin, phrase.end});
    return phrase;
}

StreamedPhrase::Phrase StreamedPhrase::take(int length)
{
    const Phrase phrase = firstPart(length);
    const int words = int(phrase.text.count(' ')) + 1;
    const int known = std::min(words, int(m_words.size()));
    m_words.remove(0, known);
    m_finishedWords += words - known;
    m_text.remove(0, length);
    m_start = phrase.end;
    return phrase;
}

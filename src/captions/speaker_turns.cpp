#include "speaker_turns.h"
#include <QHash>

void SpeakerTurns::add(const QList<Turn>& turns, qint64 until)
{
    m_until = until;
    m_turns.removeIf([until](const Turn& turn) { return turn.end < until - KEPT; });
    for (const Turn& turn : turns) {
        const auto known = std::find_if(m_turns.begin(), m_turns.end(), [&turn](const Turn& other) {
            return other.speaker == turn.speaker && other.start == turn.start;
        });
        if (known == m_turns.end()) m_turns.append(turn);
        else known->end = turn.end;
    }
}

int SpeakerTurns::speakerBetween(qint64 start, qint64 end) const
{
    QHash<int, qint64> spoken;
    int longest = -1, nearest = -1;
    qint64 distance = MAX_DISTANCE;
    for (const Turn& turn : m_turns) {
        const qint64 overlap = qMin(end, turn.end) - qMax(start, turn.start);
        if (overlap > 0) {
            spoken[turn.speaker] += overlap;
            if (longest < 0 || spoken[turn.speaker] > spoken[longest]) longest = turn.speaker;
        } else if (-overlap < distance) {
            distance = -overlap;
            nearest = turn.speaker;
        }
    }
    return longest >= 0 ? longest : nearest;
}

QList<RecognizedText> SpeakerTurns::split(const RecognizedText& text) const
{
    QList<RecognizedText> parts;
    qint64 start = text.start;
    int position = 0;
    for (const auto& sentence : text.sentences) {
        const qint64 end = qMax(start + 1, sentence.end);  // Saved texts are found by their start
        const int speaker = speakerBetween(start, end);
        const QString words = text.text.mid(position, sentence.length);
        if (parts.isEmpty() || (speaker >= 0 && parts.last().speaker >= 0 && parts.last().speaker != speaker)) {
            parts.append(text);
            parts.last().sentences.clear();
            parts.last().text.clear();
            parts.last().start = start;
        }
        RecognizedText& part = parts.last();
        if (speaker >= 0) part.speaker = speaker;
        part.text += words;
        part.end = end;
        start = end;
        position += sentence.length;
    }
    if (parts.isEmpty()) {
        parts.append(text);
        parts.last().speaker = speakerBetween(text.start, text.end);
    }
    parts.last().end = text.end;
    for (RecognizedText& part : parts) part.text = part.text.trimmed();
    return parts;
}

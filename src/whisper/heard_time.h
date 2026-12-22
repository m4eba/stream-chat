#ifndef HEARD_TIME_H
#define HEARD_TIME_H

#include <QList>

// Where samples that a model heard are in a stream, of which it may not have heard everything
class HeardTime {
public:
    void skip(qint64 samples)
    {
        if (samples > 0) m_gaps.append({m_heard, samples});
    }
    void hear(qint64 samples) { m_heard += samples; }

    qint64 positionOf(qint64 heard) const
    {
        qint64 position = heard;
        for (const Gap& gap : m_gaps)
            if (gap.at <= heard) position += gap.length;
        return position;
    }
    qint64 position() const { return positionOf(m_heard); }

private:
    struct Gap {
        qint64 at = 0;  // In what was heard
        qint64 length = 0;
    };

    QList<Gap> m_gaps;
    qint64 m_heard = 0;
};

#endif // HEARD_TIME_H

#ifndef SPEECH_SEGMENTER_H
#define SPEECH_SEGMENTER_H

#include <QtGlobal>
#include <optional>
#include <vector>

/**
 * Cuts a stream's audio into phrases, at pauses where possible. Gets the audio
 * in windows, each with the probability that somebody speaks in it.
 */
class SpeechSegmenter {
public:
    static constexpr int WINDOW_SIZE = 512;  // Samples: 32 ms, given by the voice detection model

    struct Phrase {
        std::vector<float> samples;
        qint64 start = 0;  // Samples since the beginning of the stream
    };

    std::optional<Phrase> add(const float* window, float speechProbability);
    // Forgets the unfinished phrase, after a gap of this many samples
    void skip(qint64 samples);

    // The phrase that somebody is still saying. Empty if there is none
    std::vector<float> unfinished() const;
    // Finishes the first part of it, which ends about after this many samples
    Phrase cut(qint64 samples);
    qint64 position() const { return m_position; }  // Samples since the beginning of the stream

private:
    std::optional<Phrase> finish();
    Phrase split(int firstWindow, int lastWindow);

    static constexpr float SPEECH_START = 0.5f;
    static constexpr float SPEECH_END = 0.35f;
    static constexpr int LEAD_IN = 10;          // Windows kept from before the speech
    static constexpr int MIN_SPEECH = 8;
    static constexpr int PAUSE = 16;
    static constexpr int SHORT_PAUSE = 8;       // Enough in phrases that are already long
    static constexpr int LONG_PHRASE = 94;      // 3 s
    static constexpr int MAX_PHRASE = 219;      // 7 s
    static constexpr int SPLIT_SEARCH = 78;     // Looks for a quiet spot in the last 2.5 s
    static constexpr int CUT_SEARCH = 9;        // and 0.3 s around a given time

    std::vector<float> m_samples;
    std::vector<float> m_probabilities;  // One for each window in m_samples
    bool m_speaking = false;
    int m_silence = 0;
    int m_speech = 0;
    qint64 m_position = 0;
};

#endif // SPEECH_SEGMENTER_H

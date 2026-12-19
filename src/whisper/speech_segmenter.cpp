#include "speech_segmenter.h"
#include <algorithm>

std::optional<SpeechSegmenter::Phrase> SpeechSegmenter::add(const float* window, float speechProbability)
{
    m_samples.insert(m_samples.end(), window, window + WINDOW_SIZE);
    m_probabilities.push_back(speechProbability);
    m_position += WINDOW_SIZE;

    if (!m_speaking) {
        if (speechProbability < SPEECH_START) {
            if (m_probabilities.size() > LEAD_IN) {
                m_samples.erase(m_samples.begin(), m_samples.begin() + WINDOW_SIZE);
                m_probabilities.erase(m_probabilities.begin());
            }
            return std::nullopt;
        }
        m_speaking = true;
        m_silence = 0;
        m_speech = 0;
    }

    if (speechProbability < SPEECH_END) {
        ++m_silence;
    } else {
        m_silence = 0;
        ++m_speech;
    }

    const int length = int(m_probabilities.size());
    if (m_silence >= (length > LONG_PHRASE ? SHORT_PAUSE : PAUSE)) return finish();
    if (length >= MAX_PHRASE) return split(length - SPLIT_SEARCH, length);
    return std::nullopt;
}

void SpeechSegmenter::skip(qint64 samples)
{
    m_samples.clear();
    m_probabilities.clear();
    m_speaking = false;
    m_position += samples;
}

std::vector<float> SpeechSegmenter::unfinished() const
{
    return m_speaking && m_speech >= MIN_SPEECH ? m_samples : std::vector<float>();
}

std::optional<SpeechSegmenter::Phrase> SpeechSegmenter::finish()
{
    std::optional<Phrase> phrase;
    if (m_speech >= MIN_SPEECH) {
        phrase.emplace();
        phrase->start = m_position - qint64(m_samples.size());
        phrase->samples = std::move(m_samples);
    }
    m_samples.clear();
    m_probabilities.clear();
    m_speaking = false;
    return phrase;
}

SpeechSegmenter::Phrase SpeechSegmenter::cut(qint64 samples)
{
    const int window = int(samples / WINDOW_SIZE);
    const int count = int(m_probabilities.size());
    const int first = std::clamp(window - CUT_SEARCH, 0, count - 1);
    return split(first, std::clamp(window + CUT_SEARCH, first + 1, count));
}

// At the quietest spot between these windows
SpeechSegmenter::Phrase SpeechSegmenter::split(int firstWindow, int lastWindow)
{
    const auto quietest = std::min_element(m_probabilities.begin() + firstWindow, m_probabilities.begin() + lastWindow);
    const auto windows = std::distance(m_probabilities.begin(), quietest) + 1;
    const auto end = m_samples.begin() + windows * WINDOW_SIZE;

    Phrase phrase;
    phrase.start = m_position - qint64(m_samples.size());
    phrase.samples.assign(m_samples.begin(), end);

    // The rest belongs to the next phrase
    m_samples.erase(m_samples.begin(), end);
    m_probabilities.erase(m_probabilities.begin(), m_probabilities.begin() + windows);
    m_speech = int(std::count_if(m_probabilities.begin(), m_probabilities.end(),
                                 [](float probability) { return probability >= SPEECH_END; }));
    return phrase;
}

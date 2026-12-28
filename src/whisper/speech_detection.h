#ifndef SPEECH_DETECTION_H
#define SPEECH_DETECTION_H

#include <QString>
#include <deque>
#include <optional>

/**
 * Decides which sound is recognized. Usually that is where the voice detection
 * model hears somebody. It misses most speech in noisy places, so then
 * everything that isn't silent is recognized, cut where it is quietest.
 *
 * Automatic: if the model hears nobody for a while, Whisper gets a piece of the
 * sound now and then. The model is ignored once Whisper understands them.
 */
class SpeechDetection {
public:
    enum class Mode { Automatic, On, Off };

    static Mode modeOf(const QString& name);  // "auto", "on" or "off"
    // Ignored: Automatic starts without the model, because it didn't help in this channel before
    void setMode(Mode mode, bool ignored = false);
    void skipped();  // Sound, because recognizing couldn't keep up

    // For each window of SpeechSegmenter: the probability that it needs
    float add(const float* window, float detected);
    bool ignoresModel() const { return m_ignored; }

    // Whether Whisper should try the last CHECKED_WINDOWS
    bool wantsCheck() const;
    // Load: how long it took, compared to the length of the sound
    void checked(bool understood, float load);
    // While the model is ignored: whether Whisper understood a phrase. Only matters if it wants to know
    bool wantsResults() const { return m_ignored && m_mode == Mode::Automatic; }
    void recognized(bool understood);

    // Which part of the last sound is speech for the model. Empty until there was enough of it
    std::optional<float> speechShare() const;
    int tried() const { return int(m_results.size()); }  // The last checks, or phrases while the model is ignored
    int understood() const;
    bool isTooSlow() const { return m_slow; }  // To ignore the model, by the last check

    static constexpr int CHECKED_WINDOWS = 156;  // 5 s
    static constexpr float HEARS_NOBODY = 0.1f;  // With a smaller share of speech Whisper checks the sound

private:
    void setIgnored(bool ignored);
    void remember(bool understood);
    bool nothingUnderstood() const { return m_results.size() == REMEMBERED_RESULTS && understood() == 0; }
    float heardShare() const;

    static constexpr float SILENCE = -55;      // dB
    static constexpr size_t REMEMBERED = 937;  // Windows: 30 s
    static constexpr size_t FIRST_CHECK = 250;  // 8 s
    static constexpr float HEARS_SOMEBODY = 0.3f;
    // Whisper understands about half of the checks of noisy speech, but none of music without singing or of noise.
    // So the model is ignored after some of the last ones, and used again after as many phrases without any
    static constexpr size_t REMEMBERED_RESULTS = 12;
    static constexpr int UNDERSTOOD = 3;
    static constexpr float HIGHEST_LOAD = 0.9f;  // With more it couldn't keep up if everything was recognized
    static constexpr int PAUSE_IF_SLOW = 9375;  // Windows without checks after sound was skipped: 5 min
    static constexpr int RARE_CHECKS = 937;  // Windows between them after that many without any: 30 s

    Mode m_mode = Mode::Automatic;
    bool m_ignored = false;
    bool m_slow = false;
    std::deque<float> m_levels;  // dB of the last windows
    std::deque<bool> m_heard;    // By the model
    std::deque<bool> m_results;  // What Whisper understood
    int m_sinceCheck = 0;        // Windows
};

// What Whisper says about music and noise: phrases from the subtitles it learned from, or the same again and again
bool looksMadeUp(const QString& text);

#endif // SPEECH_DETECTION_H

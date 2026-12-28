#include "speech_detection.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <vector>
#include "speech_segmenter.h"

SpeechDetection::Mode SpeechDetection::modeOf(const QString& name)
{
    return name == "on" ? Mode::On : name == "off" ? Mode::Off : Mode::Automatic;
}

void SpeechDetection::setMode(Mode mode, bool ignored)
{
    m_mode = mode;
    setIgnored(mode == Mode::Off || (mode == Mode::Automatic && ignored));
}

void SpeechDetection::setIgnored(bool ignored)
{
    m_ignored = ignored;
    m_slow = false;
    m_heard.clear();
    m_results.clear();
    m_sinceCheck = 0;
}

void SpeechDetection::skipped()
{
    m_levels.clear();
    m_heard.clear();
    m_sinceCheck = 0;
    if (!wantsResults()) return;
    setIgnored(false);
    m_slow = true;
    m_sinceCheck = -PAUSE_IF_SLOW;
}

float SpeechDetection::add(const float* window, float detected)
{
    double power = 0;
    for (int i = 0; i < SpeechSegmenter::WINDOW_SIZE; ++i) power += window[i] * window[i];
    const float level = 10 * std::log10(float(power / SpeechSegmenter::WINDOW_SIZE) + 1e-9f);
    m_levels.push_back(level);
    if (m_levels.size() > REMEMBERED) m_levels.pop_front();
    m_heard.push_back(detected >= 0.5f);
    if (m_heard.size() > REMEMBERED) m_heard.pop_front();
    ++m_sinceCheck;

    if (m_ignored && m_mode == Mode::Automatic && m_heard.size() == REMEMBERED && heardShare() >= HEARS_SOMEBODY)
        setIgnored(false);
    if (!m_ignored || level < SILENCE) return detected;

    // Always speech, but less where it is quiet, so that phrases are cut there
    std::vector<float> levels(m_levels.begin(), m_levels.end());
    const auto quiet = levels.begin() + qsizetype(levels.size() / 10);
    std::nth_element(levels.begin(), quiet, levels.end());
    return 0.5f + std::clamp((level - *quiet) / 50, 0.0f, 0.4f);
}

float SpeechDetection::heardShare() const
{
    return m_heard.empty() ? 0 : float(std::count(m_heard.begin(), m_heard.end(), true)) / float(m_heard.size());
}

std::optional<float> SpeechDetection::speechShare() const
{
    return m_heard.size() < FIRST_CHECK ? std::nullopt : std::optional(heardShare());
}

bool SpeechDetection::wantsCheck() const
{
    if (m_mode != Mode::Automatic || m_ignored) return false;
    if (m_sinceCheck < (nothingUnderstood() ? RARE_CHECKS : CHECKED_WINDOWS)) return false;
    if (m_heard.size() < FIRST_CHECK || heardShare() >= HEARS_NOBODY) return false;
    const auto loud = std::count_if(m_levels.end() - CHECKED_WINDOWS, m_levels.end(),
                                    [](float level) { return level >= SILENCE; });
    return loud > CHECKED_WINDOWS / 2;
}

void SpeechDetection::remember(bool understood)
{
    m_results.push_back(understood);
    if (m_results.size() > REMEMBERED_RESULTS) m_results.pop_front();
}

int SpeechDetection::understood() const
{
    return int(std::count(m_results.begin(), m_results.end(), true));
}

void SpeechDetection::checked(bool understood, float load)
{
    m_slow = load > HIGHEST_LOAD;
    remember(understood);
    m_sinceCheck = m_slow ? -int(10 * load * CHECKED_WINDOWS) : 0;
    if (!m_slow && this->understood() >= UNDERSTOOD) setIgnored(true);
}

void SpeechDetection::recognized(bool understood)
{
    if (!wantsResults()) return;
    remember(understood);
    if (nothingUnderstood()) setIgnored(false);
}

bool looksMadeUp(const QString& text)
{
    static const QRegularExpression other(R"([^\p{L}\p{N}]+)");
    static const QRegularExpression typical(
        R"(^(you|so|foreign)$|thanksforwatching|thankyouforwatching|ご視聴ありがとうございま|チャンネル登録)");
    static const QRegularExpression repeated[] = {QRegularExpression(R"((.{2,7}?)\1{3,})"),
                                                  QRegularExpression(R"((.{8,}?)\1{2,})")};
    const QString letters = QString(text).remove(other).toLower();
    if (letters.size() < 2 || letters.contains(typical)) return true;
    for (const QRegularExpression& expression : repeated) {
        const auto match = expression.match(letters);
        if (match.hasMatch() && match.capturedLength() * 10 >= letters.size() * 6) return true;
    }
    return false;
}

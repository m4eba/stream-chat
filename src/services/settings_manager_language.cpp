// Settings for captions and translation
#include "settings_manager.h"
#include <QLocale>
#include <QStandardPaths>

namespace {

template <typename Enum>
Enum readEnum(const QSettings& settings, const QString& key, Enum fallback, Enum last)
{
    const int value = settings.value(key, static_cast<int>(fallback)).toInt();
    return value >= 0 && value <= static_cast<int>(last) ? static_cast<Enum>(value) : fallback;
}

QString channelEntry(PlatformType platform, const QString& channelName)
{
    return QString("%1:%2").arg(static_cast<int>(platform)).arg(channelName.toLower());
}

}  // namespace

CaptionMode SettingsManager::captionMode() const
{
    return readEnum(m_settings, "captions/mode", CaptionMode::Off, CaptionMode::Both);
}

void SettingsManager::setCaptionMode(CaptionMode mode)
{
    m_settings.setValue("captions/mode", static_cast<int>(mode));
    emit settingsChanged();
}

CaptionSize SettingsManager::captionSize() const
{
    return readEnum(m_settings, "captions/size", CaptionSize::Normal, CaptionSize::Large);
}

void SettingsManager::setCaptionSize(CaptionSize size)
{
    m_settings.setValue("captions/size", static_cast<int>(size));
    emit settingsChanged();
}

double SettingsManager::captionLinger() const
{
    return qBound(0.0, m_settings.value("captions/linger", 1.0).toDouble(), 10.0);
}

void SettingsManager::setCaptionLinger(double seconds)
{
    m_settings.setValue("captions/linger", seconds);
    emit settingsChanged();
}

QColor SettingsManager::captionColor() const
{
    return m_settings.value("captions/color", QColor(Qt::white)).value<QColor>();
}

void SettingsManager::setCaptionColor(const QColor& color)
{
    m_settings.setValue("captions/color", color);
    emit settingsChanged();
}

QColor SettingsManager::captionTranslationColor() const
{
    return m_settings.value("captions/translationColor", QColor("#ffe066")).value<QColor>();
}

void SettingsManager::setCaptionTranslationColor(const QColor& color)
{
    m_settings.setValue("captions/translationColor", color);
    emit settingsChanged();
}

QColor SettingsManager::captionBackground() const
{
    return m_settings.value("captions/background", QColor(0, 0, 0, 170)).value<QColor>();
}

void SettingsManager::setCaptionBackground(const QColor& color)
{
    m_settings.setValue("captions/background", color);
    emit settingsChanged();
}

int SettingsManager::captionOpacity() const
{
    return qRound(captionBackground().alphaF() * 100);
}

void SettingsManager::setCaptionOpacity(int percent)
{
    QColor color = captionBackground();
    color.setAlphaF(qBound(0, percent, 100) / 100.0);
    setCaptionBackground(color);
}

QString SettingsManager::speechModel() const
{
    return m_settings.value("captions/speechModel", "base").toString();
}

void SettingsManager::setSpeechModel(const QString& name)
{
    m_settings.setValue("captions/speechModel", name);
    emit settingsChanged();
}

QString SettingsManager::speechLanguage() const
{
    return m_settings.value("captions/speechLanguage", "auto").toString();
}

void SettingsManager::setSpeechLanguage(const QString& code)
{
    m_settings.setValue("captions/speechLanguage", code);
    emit settingsChanged();
}

SpeechDetectionMode SettingsManager::speechDetection() const
{
    return readEnum(m_settings, "captions/speechDetection", SpeechDetectionMode::Automatic, SpeechDetectionMode::Off);
}

void SettingsManager::setSpeechDetection(SpeechDetectionMode mode)
{
    m_settings.setValue("captions/speechDetection", static_cast<int>(mode));
    emit settingsChanged();
}

QString SettingsManager::speechLanguage(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("captions/channelLanguages/" + channelEntry(platform, channelName), speechLanguage())
        .toString();
}

void SettingsManager::setSpeechLanguage(PlatformType platform, const QString& channelName, const QString& codes)
{
    const QString key = "captions/channelLanguages/" + channelEntry(platform, channelName);
    if (codes == speechLanguage()) m_settings.remove(key);
    else m_settings.setValue(key, codes);
    emit speechSettingsChanged(platform, channelName);
}

SpeechDetectionMode SettingsManager::speechDetection(PlatformType platform, const QString& channelName) const
{
    return readEnum(m_settings, "captions/channelDetection/" + channelEntry(platform, channelName), speechDetection(),
                    SpeechDetectionMode::Off);
}

void SettingsManager::setSpeechDetection(PlatformType platform, const QString& channelName, SpeechDetectionMode mode)
{
    const QString key = "captions/channelDetection/" + channelEntry(platform, channelName);
    if (mode == speechDetection()) m_settings.remove(key);
    else m_settings.setValue(key, static_cast<int>(mode));
    emit speechSettingsChanged(platform, channelName);
}

bool SettingsManager::missesSpeech(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("captions/missedSpeech").toStringList().contains(channelEntry(platform, channelName));
}

void SettingsManager::setMissesSpeech(PlatformType platform, const QString& channelName, bool misses)
{
    QStringList channels = m_settings.value("captions/missedSpeech").toStringList();
    channels.removeAll(channelEntry(platform, channelName));
    if (misses) channels.append(channelEntry(platform, channelName));
    m_settings.setValue("captions/missedSpeech", channels);
}

bool SettingsManager::speechUsesGpu() const
{
    return m_settings.value("captions/useGpu", true).toBool();
}

void SettingsManager::setSpeechUsesGpu(bool gpu)
{
    m_settings.setValue("captions/useGpu", gpu);
    emit settingsChanged();
}

bool SettingsManager::speechStreaming() const
{
    return m_settings.value("captions/streaming", true).toBool();
}

void SettingsManager::setSpeechStreaming(bool streaming)
{
    m_settings.setValue("captions/streaming", streaming);
    emit settingsChanged();
}

bool SettingsManager::speakerColors() const
{
    return m_settings.value("captions/speakerColors", false).toBool();
}

void SettingsManager::setSpeakerColors(bool enable)
{
    m_settings.setValue("captions/speakerColors", enable);
    emit settingsChanged();
}

TranslationBackend SettingsManager::translationBackend() const
{
    return readEnum(m_settings, "translation/backend", TranslationBackend::OpenAiApi,
                    TranslationBackend::Whisper);
}

void SettingsManager::setTranslationBackend(TranslationBackend backend)
{
    m_settings.setValue("translation/backend", static_cast<int>(backend));
    emit settingsChanged();
}

QString SettingsManager::translationLanguage() const
{
    const QString language = m_settings.value("translation/language").toString();
    return language.isEmpty() ? QLocale::languageToString(QLocale::system().language()) : language;
}

void SettingsManager::setTranslationLanguage(const QString& language)
{
    m_settings.setValue("translation/language", language);
    emit settingsChanged();
}

QString SettingsManager::translationBackendName(TranslationBackend backend)
{
    switch (backend) {
        case TranslationBackend::OpenAiApi: return "openai";
        case TranslationBackend::ClaudeApi: return "claude";
        case TranslationBackend::CodexCli: return "codex";
        case TranslationBackend::ClaudeCodeCli: return "claude-code";
        case TranslationBackend::Local: return "local";
        case TranslationBackend::Whisper: return "whisper";
    }
    return {};
}

QStringList SettingsManager::suggestedTranslationModels(TranslationBackend backend) const
{
    const QStringList known = m_settings.value("translation/models-" + translationBackendName(backend)).toStringList();
    if (!known.isEmpty()) return known;

    // Until TranslationModels has asked the service
    switch (backend) {
        case TranslationBackend::OpenAiApi:
        case TranslationBackend::CodexCli:
            return {"gpt-6-luna", "gpt-6.1-terra", "gpt-6.2-sol"};
        case TranslationBackend::ClaudeApi:
            return {"claude-opus-5-6", "claude-sonnet-5-6", "claude-haiku-5-5"};
        case TranslationBackend::ClaudeCodeCli:
            return {"opus", "sonnet", "haiku"};  // Claude Code uses the newest one of them
        case TranslationBackend::Local:
            return {"hy-mt3"};
        case TranslationBackend::Whisper:
            return {"whisper"};
    }
    return {};
}

void SettingsManager::setSuggestedTranslationModels(TranslationBackend backend, const QStringList& models)
{
    m_settings.setValue("translation/models-" + translationBackendName(backend), models);
}

QString SettingsManager::translationModel(TranslationBackend backend) const
{
    const QString model = m_settings.value("translation/model-" + translationBackendName(backend)).toString();
    return model.isEmpty() ? suggestedTranslationModels(backend).first() : model;
}

void SettingsManager::setTranslationModel(TranslationBackend backend, const QString& model)
{
    m_settings.setValue("translation/model-" + translationBackendName(backend), model.trimmed());
    emit settingsChanged();
}

QString SettingsManager::translationApiKey(TranslationBackend backend) const
{
    return m_settings.value("translation/key-" + translationBackendName(backend)).toString();
}

void SettingsManager::setTranslationApiKey(TranslationBackend backend, const QString& key)
{
    m_settings.setValue("translation/key-" + translationBackendName(backend), key.trimmed());
    emit settingsChanged();
}

QByteArray SettingsManager::translationKeyVariable(TranslationBackend backend)
{
    if (backend == TranslationBackend::OpenAiApi) return "OPENAI_API_KEY";
    if (backend == TranslationBackend::ClaudeApi) return "ANTHROPIC_API_KEY";
    return {};
}

bool SettingsManager::translationUsesGpu() const
{
    return m_settings.value("translation/useGpu", true).toBool();
}

void SettingsManager::setTranslationUsesGpu(bool gpu)
{
    m_settings.setValue("translation/useGpu", gpu);
    emit settingsChanged();
}

bool SettingsManager::translatesChat(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("translation/chats").toStringList().contains(channelEntry(platform, channelName));
}

void SettingsManager::setTranslatesChat(PlatformType platform, const QString& channelName, bool translate)
{
    QStringList chats = m_settings.value("translation/chats").toStringList();
    chats.removeAll(channelEntry(platform, channelName));
    if (translate) chats.append(channelEntry(platform, channelName));
    m_settings.setValue("translation/chats", chats);
    emit chatTranslationToggled(platform, channelName);
}

bool SettingsManager::translatesInput(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("translation/inputs").toStringList().contains(channelEntry(platform, channelName));
}

void SettingsManager::setTranslatesInput(PlatformType platform, const QString& channelName, bool translate)
{
    QStringList inputs = m_settings.value("translation/inputs").toStringList();
    inputs.removeAll(channelEntry(platform, channelName));
    if (translate) inputs.append(channelEntry(platform, channelName));
    m_settings.setValue("translation/inputs", inputs);
    emit inputTranslationChanged(platform, channelName);
}

QString SettingsManager::inputLanguage(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("translation/inputLanguage/" + channelEntry(platform, channelName)).toString();
}

void SettingsManager::setInputLanguage(PlatformType platform, const QString& channelName, const QString& language)
{
    const QString key = "translation/inputLanguage/" + channelEntry(platform, channelName);
    if (language.isEmpty()) m_settings.remove(key);
    else m_settings.setValue(key, language);
    emit inputTranslationChanged(platform, channelName);
}

QStringList SettingsManager::languageCodes()
{
    return {"ar", "bg", "cs", "da", "de", "el", "en", "es", "et", "fi", "fr", "he",
            "hi", "hr", "hu", "id", "it", "ja", "ko", "lt", "lv", "ms", "nl", "no",
            "pl", "pt", "ro", "ru", "sk", "sl", "sr", "sv", "th", "tl", "tr", "uk",
            "vi", "zh"};
}

QStringList SettingsManager::languageNames()
{
    QStringList names;
    for (const QString& code : languageCodes()) names.append(languageName(code));
    names.sort();
    return names;
}

QString SettingsManager::languageName(const QString& code)
{
    const QLocale::Language language = QLocale(code).language();
    return code.isEmpty() || language == QLocale::C || language == QLocale::AnyLanguage
        ? QString() : QLocale::languageToString(language);
}

ReplaySource SettingsManager::replaySource() const
{
    return readEnum(m_settings, "vods/chatSource", ReplaySource::Platform, ReplaySource::LocalLogs);
}

void SettingsManager::setReplaySource(ReplaySource source)
{
    m_settings.setValue("vods/chatSource", static_cast<int>(source));
}

double SettingsManager::replayOffset(PlatformType platform, const QString& channelName) const
{
    return m_settings.value("vods/chatOffset/" + channelEntry(platform, channelName)).toDouble();
}

void SettingsManager::setReplayOffset(PlatformType platform, const QString& channelName, double seconds)
{
    m_settings.setValue("vods/chatOffset/" + channelEntry(platform, channelName), seconds);
}

bool SettingsManager::showsVodGrid() const
{
    return m_settings.value("vods/grid", true).toBool();
}

void SettingsManager::setShowsVodGrid(bool grid)
{
    m_settings.setValue("vods/grid", grid);
}

bool SettingsManager::enableTranscriptLogging() const
{
    return m_settings.value("captions/enableLogging", false).toBool();
}

void SettingsManager::setEnableTranscriptLogging(bool enable)
{
    m_settings.setValue("captions/enableLogging", enable);
    emit settingsChanged();
}

QString SettingsManager::transcriptLogPath() const
{
    const QString path = m_settings.value("captions/logPath").toString();
    if (!path.isEmpty()) return path;
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/transcripts";
}

void SettingsManager::setTranscriptLogPath(const QString& path)
{
    m_settings.setValue("captions/logPath", path);
    emit settingsChanged();
}

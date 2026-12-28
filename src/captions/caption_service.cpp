#include "caption_service.h"
#include <QLocale>
#include "core/caption_trace.h"
#include "local_models/local_model.h"
#include "services/chat_logger.h"
#include "services/settings_manager.h"
#include "whisper/whisper_protocol.h"

namespace {
const QString WHISPER_LANGUAGE = "English";  // The only one it can translate to

bool whisperTranslates()  // Instead of a translation service
{
    return SettingsManager::instance()->translationBackend() == TranslationBackend::Whisper;
}

QString whisperProblem()
{
    const LocalModel model = LocalModel::speech(SettingsManager::instance()->speechModel());
    if (model.translates()) return {};
    return model.title() + " can't translate. Choose Whisper Medium, Small, Base or Tiny as the speech model, "
                           "or another translation service, in Settings → Captions & Translation";
}
}

CaptionStream::CaptionStream(quint32 id, PlatformType platform, const QString& channelName, WhisperClient* whisper)
    : m_id(id)
    , m_platform(platform)
    , m_channelName(channelName)
    , m_whisper(whisper)
    , m_translations({0, 5, 8, 3})
{
    m_slowTimer.setSingleShot(true);
    m_slowTimer.setInterval(SLOW_SHOWN);
    connect(&m_slowTimer, &QTimer::timeout, this, &CaptionStream::statusChanged);

    connect(m_whisper, &WhisperClient::statusChanged, this, &CaptionStream::statusChanged);
    connect(&m_whisper->server(), &ModelServer::ready, this, &CaptionStream::loadTranslation);
    connect(m_whisper, &WhisperClient::textRecognized, this, [this](quint32 stream, const RecognizedText& text) {
        if (stream != m_id) return;
        m_texts.append(text);
        addTexts();
    });
    connect(m_whisper, &WhisperClient::speakersHeard, this,
            [this](quint32 stream, const QList<SpeakerTurns::Turn>& turns, qint64 until) {
        if (stream != m_id) return;
        m_speakers.add(turns, until);
        addTexts();
    });
    m_speakerTimer.setSingleShot(true);
    m_speakerTimer.setInterval(MAX_SPEAKER_DELAY);
    connect(&m_speakerTimer, &QTimer::timeout, this, [this] { addTexts(true); });
    connect(m_whisper, &WhisperClient::audioSkipped, this, [this](quint32 stream) {
        if (stream == m_id) showSlow();
    });

    connect(&m_translations, &TranslationQueue::translated, this, &CaptionStream::onTranslated);
    connect(&m_translations, &TranslationQueue::failed, this, [this](const QStringList& ids, const QString& error) {
        m_translationError = error;
        for (const QString& id : ids)
            showTranslation(m_translating.take(id).position, id, {});
        emit statusChanged();
    });
    connect(m_whisper, &WhisperClient::translated, this,
            [this](quint32 stream, const QString& id, const QString& translation) {
        if (stream == m_id && m_translating.contains(id)) onTranslated(id, translation, WHISPER_LANGUAGE);
    });
    connect(m_whisper, &WhisperClient::detectionChanged, this, [this](quint32 stream, bool ignored) {
        if (stream != m_id) return;
        CaptionTrace::write("detection", {{"ignored", ignored}});
        SettingsManager::instance()->setMissesSpeech(m_platform, m_channelName, ignored);
    });
    connect(SettingsManager::instance(), &SettingsManager::speechSettingsChanged, this, &CaptionStream::updateOptions);
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] {
        updateOptions();
        loadTranslation();
        emit statusChanged();
    });
    m_options = options();
    m_whisper->open(m_id, m_options);
}

CaptionStream::~CaptionStream()
{
    if (m_whisper) m_whisper->close(m_id);
    if (m_translator) m_translator->keepLoaded(this, false);
}

WhisperClient::Options CaptionStream::options() const
{
    const auto* settings = SettingsManager::instance();
    const SpeechDetectionMode mode = settings->speechDetection(m_platform, m_channelName);
    return {settings->speechLanguage(m_platform, m_channelName),
            mode == SpeechDetectionMode::On ? "on" : mode == SpeechDetectionMode::Off ? "off" : "auto",
            settings->missesSpeech(m_platform, m_channelName)};
}

void CaptionStream::updateOptions()
{
    const WhisperClient::Options options = this->options();
    if (!m_whisper || (options.language == m_options.language && options.detection == m_options.detection)) return;
    m_options = options;
    m_whisper->change(m_id, options);
}

void CaptionStream::addSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time)
{
    const qint64 sample = m_whisper ? m_whisper->addAudio(m_id, samples) : -1;
    if (sample < 0) return;
    if (sample == 0) {  // The server was started again
        addTexts(true);
        m_marks.clear();
        m_speakers.clear();
    }
    if (!m_marks.isEmpty()) {
        const PlayPosition expected = positionOf(sample * 1000 / WhisperProtocol::SAMPLE_RATE);
        if (position.part == expected.part && qAbs(expected.until(position)) < 0.05) return;
    }
    if (m_marks.size() >= KEPT_MARKS) m_marks.removeFirst();
    m_marks.append({sample, position, time});
}

const CaptionStream::Mark* CaptionStream::markOf(qint64 sample) const
{
    for (auto mark = m_marks.crbegin(); mark != m_marks.crend(); ++mark)
        if (sample >= mark->sample) return &*mark;
    return nullptr;
}

PlayPosition CaptionStream::positionOf(qint64 milliseconds) const
{
    const qint64 sample = milliseconds * WhisperProtocol::SAMPLE_RATE / 1000;
    const Mark* mark = markOf(sample);
    if (!mark) return {};
    return {mark->position.part, mark->position.seconds + double(sample - mark->sample) / WhisperProtocol::SAMPLE_RATE};
}

QDateTime CaptionStream::timeOf(qint64 milliseconds) const
{
    const qint64 sample = milliseconds * WhisperProtocol::SAMPLE_RATE / 1000;
    const Mark* mark = markOf(sample);
    if (!mark) return QDateTime::currentDateTime();
    return mark->time.addMSecs((sample - mark->sample) * 1000 / WhisperProtocol::SAMPLE_RATE).toLocalTime();
}

void CaptionStream::setPosition(const PlayPosition& position)
{
    if (position.part != m_position.part) {
        // The rest of the previous part was left out
        m_waiting.removeIf([&](const Event& event) { return event.position.part < position.part; });
    }
    m_position = position;
    for (int i = 0; i < m_waiting.size();) {
        if (!isDue(m_waiting[i].position)) {
            ++i;
            continue;
        }
        m_waiting.takeAt(i).show();
    }
}

bool CaptionStream::isDue(const PlayPosition& position) const
{
    if (position.part != m_position.part) return position.part < m_position.part;
    return position.until(m_position) >= LEAD_IN;
}

int CaptionStream::millisecondsUntil(const PlayPosition& position) const
{
    if (position.part != m_position.part) return 0;
    return qRound(1000 * qBound(0.0, m_position.until(position), MAX_SPEAKING));
}

void CaptionStream::measureDelay(ModelStats::Series& series, const PlayPosition& position) const
{
    if (!isDue(position)) series.add(0);
    else if (position.part == m_position.part) series.add(position.until(m_position) - LEAD_IN);
}

void CaptionStream::showAt(const PlayPosition& position, std::function<void()> show)
{
    if (isDue(position)) show();
    else m_waiting.append({position, std::move(show)});
}

void CaptionStream::showTranslation(const PlayPosition& position, const QString& id, const QString& translation)
{
    showAt(position, [=] { emit captionTranslated(id, translation); });
}

void CaptionStream::setTranslated(bool translated)
{
    m_translated = translated;
    if (translated) return loadTranslation();
    if (m_translator) m_translator->keepLoaded(this, false);
    m_translations.clear();
    m_translating.clear();
    m_translationError.clear();
}

// After the speech model, which needs the GPU's memory more
void CaptionStream::loadTranslation()
{
    if (!m_translated) return;
    if (whisperTranslates()) {
        if (m_translator) m_translator->keepLoaded(this, false);
        return;
    }
    if (!m_whisper || !m_whisper->server().isReady()) return;
    m_translator = TranslationClient::instance();
    m_translator->keepLoaded(this, true);
}

QString CaptionStream::status() const
{
    if (m_whisper && !m_whisper->status().isEmpty()) return m_whisper->status();
    if (m_slowTimer.isActive()) return "This computer can't keep up, choose a smaller speech model in the settings";
    if (m_translated && whisperTranslates() && !whisperProblem().isEmpty()) return whisperProblem();
    if (!m_translationError.isEmpty()) return "Can't translate: " + m_translationError;
    return {};
}

void CaptionStream::showSlow()
{
    m_slowTimer.start();
    emit statusChanged();
}

void CaptionStream::addTexts(bool all)
{
    m_speakerTimer.stop();
    while (!m_texts.isEmpty()) {
        const RecognizedText& text = m_texts.first();
        if (text.finished && !all && !m_speakers.knowsUntil(text.end)) {
            m_speakerTimer.start();
            return;
        }
        if (!text.finished) addPreview(text);
        else for (const RecognizedText& part : m_speakers.split(text)) addCaption(part);
        m_texts.removeFirst();
    }
}

void CaptionStream::addPreview(const RecognizedText& text)
{
    const QString id = QString::number(m_captionCount + 1);
    const int speaker = m_speakers.speakerBetween(text.start, text.end);
    CaptionTrace::write("preview", {{"id", id}, {"text", text.text}, {"language", text.language}, {"speaker", speaker},
                                    {"start", positionOf(text.start).seconds}, {"end", positionOf(text.end).seconds}});
    showAt(positionOf(text.start), [=] { emit captionPreviewed(id, text.text, text.certain, speaker); });
}

void CaptionStream::addCaption(const RecognizedText& text)
{
    const QString id = QString::number(++m_captionCount);
    const Phrase phrase{positionOf(text.start), timeOf(text.start), text.text, text.speaker};
    const PlayPosition spoken = positionOf(text.end);
    CaptionTrace::write("caption", {{"id", id}, {"text", text.text}, {"language", text.language},
                                    {"speaker", text.speaker}, {"start", phrase.position.seconds},
                                    {"end", spoken.seconds}});
    log(phrase.time, {}, phrase.speaker, phrase.text);
    measureDelay(CaptionService::instance()->captionDelays, phrase.position);
    showAt(phrase.position, [=] { emit captionAdded(id, phrase.text, millisecondsUntil(spoken), phrase.speaker); });

    if (!m_translated) return;
    const auto* settings = SettingsManager::instance();
    const QString wanted = whisperTranslates() ? WHISPER_LANGUAGE : settings->translationLanguage();
    if (QLocale::languageToString(QLocale(text.language).language()) == wanted) {
        log(phrase.time, wanted, phrase.speaker, phrase.text);  // So that the translation has no gaps
        showTranslation(phrase.position, id, {});
        return;
    }
    if (!whisperTranslates()) {
        m_translating.insert(id, phrase);
        m_translations.add(id, phrase.text);
    } else if (whisperProblem().isEmpty() && m_whisper->server().isReady()) {
        m_translating.insert(id, phrase);
        m_whisper->translate(m_id, id, text);
    } else {
        showTranslation(phrase.position, id, {});
    }
}

// An empty language means the original
void CaptionStream::log(const QDateTime& time, const QString& language, int speaker, const QString& text) const
{
    if (!CaptionService::instance()->writesLog(this)) return;
    const QString line = speaker < 0 ? text : QString("Speaker %1: %2").arg(speaker + 1).arg(text);
    ChatLogger::instance()->logCaptionTranslation(m_platform, m_channelName, time, language, line);
}

void CaptionStream::onTranslated(const QString& id, const QString& translation, const QString& language)
{
    const Phrase phrase = m_translating.take(id);
    CaptionTrace::write("translation", {{"id", id}, {"text", translation}});
    if (!translation.isEmpty()) measureDelay(CaptionService::instance()->translationDelays, phrase.position);
    log(phrase.time, language, phrase.speaker, translation.isEmpty() ? phrase.text : translation);
    showTranslation(phrase.position, id, translation);

    if (m_translationError.isEmpty()) return;
    m_translationError.clear();
    emit statusChanged();
}

CaptionService* CaptionService::s_instance = nullptr;

CaptionService* CaptionService::instance()
{
    if (!s_instance) s_instance = new CaptionService();
    return s_instance;
}

void CaptionService::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

QString CaptionService::problem(bool translated)
{
    if (!LocalModel::speech(SettingsManager::instance()->speechModel()).isInstalled())
        return WhisperClient::MODEL_MISSING;
    if (!translated) return {};
    return whisperTranslates() ? whisperProblem() : TranslationClient::problem();
}

std::unique_ptr<CaptionStream> CaptionService::createStream(PlatformType platform, const QString& channelName,
                                                            bool isLogged)
{
    m_streams.removeAll(nullptr);
    m_loggedStreams.removeAll(nullptr);
    auto stream = std::make_unique<CaptionStream>(++m_lastId, platform, channelName, &m_whisper);
    m_streams.append(stream.get());
    if (isLogged) m_loggedStreams.append(stream.get());
    return stream;
}

QList<CaptionStream*> CaptionService::streams() const
{
    QList<CaptionStream*> result;
    for (const auto& stream : m_streams)
        if (stream) result.append(stream);
    return result;
}

bool CaptionService::writesLog(const CaptionStream* stream) const
{
    for (const auto& other : m_loggedStreams)
        if (other && other->platform() == stream->platform()
            && other->channelName().compare(stream->channelName(), Qt::CaseInsensitive) == 0)
            return other == stream;
    return false;
}

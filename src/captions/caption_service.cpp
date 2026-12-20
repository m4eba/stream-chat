#include "caption_service.h"
#include <QLocale>
#include "services/chat_logger.h"
#include "services/settings_manager.h"
#include "whisper/whisper_protocol.h"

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
    connect(m_whisper, &WhisperClient::textRecognized, this, &CaptionStream::onTextRecognized);
    connect(m_whisper, &WhisperClient::textPreviewed, this, &CaptionStream::onTextPreviewed);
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
    m_whisper->open(m_id);
}

CaptionStream::~CaptionStream()
{
    if (m_whisper) m_whisper->close(m_id);
}

void CaptionStream::addSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time)
{
    const qint64 sample = m_whisper ? m_whisper->addAudio(m_id, samples) : -1;
    if (sample < 0) return;
    if (sample == 0) m_marks.clear();  // The server was started again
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
    if (translated) return;
    m_translations.clear();
    m_translating.clear();
    m_translationError.clear();
}

QString CaptionStream::status() const
{
    if (m_whisper && !m_whisper->status().isEmpty()) return m_whisper->status();
    if (m_slowTimer.isActive()) return "This computer can't keep up, choose a smaller speech model in the settings";
    if (!m_translationError.isEmpty()) return "Can't translate: " + m_translationError;
    return {};
}

void CaptionStream::showSlow()
{
    m_slowTimer.start();
    emit statusChanged();
}

void CaptionStream::onTextPreviewed(quint32 stream, const QString& text, int certain, qint64 start)
{
    if (stream != m_id) return;
    const QString id = QString::number(m_captionCount + 1);
    showAt(positionOf(start), [=] { emit captionPreviewed(id, text, certain); });
}

void CaptionStream::onTextRecognized(quint32 stream, const QString& text, const QString& language, qint64 start,
                                     qint64 end)
{
    if (stream != m_id) return;

    const QString id = QString::number(++m_captionCount);
    const QDateTime time = timeOf(start);
    const PlayPosition position = positionOf(start), spoken = positionOf(end);
    if (CaptionService::instance()->writesLog(this))
        ChatLogger::instance()->logCaption(m_platform, m_channelName, time, text);
    measureDelay(CaptionService::instance()->captionDelays, position);
    showAt(position, [=] { emit captionAdded(id, text, millisecondsUntil(spoken)); });

    if (!m_translated) return;
    const QString wanted = SettingsManager::instance()->translationLanguage();
    if (QLocale::languageToString(QLocale(language).language()) == wanted) {
        // So that the log of the translation has no gaps
        if (CaptionService::instance()->writesLog(this))
            ChatLogger::instance()->logCaptionTranslation(m_platform, m_channelName, time, wanted, text);
        showTranslation(position, id, {});
        return;
    }
    m_translating.insert(id, {position, time, text});
    m_translations.add(id, text);
}

void CaptionStream::onTranslated(const QString& id, const QString& translation, const QString& language)
{
    const Phrase phrase = m_translating.take(id);
    if (!translation.isEmpty()) measureDelay(CaptionService::instance()->translationDelays, phrase.position);
    if (CaptionService::instance()->writesLog(this))
        ChatLogger::instance()->logCaptionTranslation(m_platform, m_channelName, phrase.time, language,
                                                      translation.isEmpty() ? phrase.text : translation);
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

std::unique_ptr<CaptionStream> CaptionService::createStream(PlatformType platform, const QString& channelName,
                                                            bool isLogged)
{
    m_loggedStreams.removeAll(nullptr);
    auto stream = std::make_unique<CaptionStream>(++m_lastId, platform, channelName, &m_whisper);
    if (isLogged) m_loggedStreams.append(stream.get());
    return stream;
}

bool CaptionService::writesLog(const CaptionStream* stream) const
{
    for (const auto& other : m_loggedStreams)
        if (other && other->platform() == stream->platform()
            && other->channelName().compare(stream->channelName(), Qt::CaseInsensitive) == 0)
            return other == stream;
    return false;
}

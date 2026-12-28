#ifndef CAPTION_SERVICE_H
#define CAPTION_SERVICE_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <functional>
#include <memory>
#include "core/models/platform_type.h"
#include "player/play_position.h"
#include "translation/translation_client.h"
#include "translation/translation_queue.h"
#include "whisper_client.h"

/**
 * What is said in a stream that is being played. Gets its sound before it is
 * heard, and shows each caption when the player reaches it.
 */
class CaptionStream : public QObject {
    Q_OBJECT

public:
    CaptionStream(quint32 id, PlatformType platform, const QString& channelName, WhisperClient* whisper);
    ~CaptionStream() override;

    quint32 id() const { return m_id; }
    PlatformType platform() const { return m_platform; }
    QString channelName() const { return m_channelName; }

    // time: when it was broadcast
    void addSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time);
    void setPosition(const PlayPosition& position);
    void setTranslated(bool translated);

    // Why there are no captions at the moment, empty if everything works
    QString status() const;

signals:
    // Somebody is still saying it, until captionAdded with the same id. Certain: characters that stayed the same
    void captionPreviewed(const QString& id, const QString& text, int certain, int speaker);
    // Speaking: ms until it was said completely, 0 if it already was. Speaker: from 0, -1 if unknown
    void captionAdded(const QString& id, const QString& text, int speaking, int speaker);
    // An empty translation means that the text already is in the language, or couldn't be translated
    void captionTranslated(const QString& id, const QString& translation);
    void statusChanged();

private:
    struct Event {
        PlayPosition position;
        std::function<void()> show;
    };
    // Where a piece of the sound belongs
    struct Mark {
        qint64 sample;  // The first one
        PlayPosition position;
        QDateTime time;
    };
    struct Phrase {
        PlayPosition position;
        QDateTime time;
        QString text;
        int speaker = -1;
    };

    // Shows texts as soon as it is known who said them. All: doesn't wait for that
    void addTexts(bool all = false);
    void addPreview(const RecognizedText& text);
    void addCaption(const RecognizedText& text);
    void onTranslated(const QString& id, const QString& translation, const QString& language);
    void showSlow();
    void updateOptions();
    WhisperClient::Options options() const;
    void loadTranslation();
    // When the player reaches the position
    void showAt(const PlayPosition& position, std::function<void()> show);
    void showTranslation(const PlayPosition& position, const QString& id, const QString& translation);
    bool isDue(const PlayPosition& position) const;
    int millisecondsUntil(const PlayPosition& position) const;
    void measureDelay(ModelStats::Series& series, const PlayPosition& position) const;
    // Of a moment in the sound that was sent. The time is in the local time zone
    PlayPosition positionOf(qint64 milliseconds) const;
    QDateTime timeOf(qint64 milliseconds) const;
    const Mark* markOf(qint64 sample) const;

    void log(const QDateTime& time, const QString& language, int speaker, const QString& text) const;

    static constexpr int MAX_SPEAKER_DELAY = 1500;
    static constexpr int SLOW_SHOWN = 15 * 1000;
    static constexpr double LEAD_IN = 0.2;  // Phrases begin shortly before the speech in them
    static constexpr int KEPT_MARKS = 50;
    static constexpr double MAX_SPEAKING = 30;  // Seconds

    const quint32 m_id;
    const PlatformType m_platform;
    const QString m_channelName;
    QPointer<WhisperClient> m_whisper;
    WhisperClient::Options m_options;
    QList<Mark> m_marks;  // Where the position doesn't follow from the one before
    PlayPosition m_position;
    QList<Event> m_waiting;  // For the player to reach them
    QList<RecognizedText> m_texts;  // For their speakers
    SpeakerTurns m_speakers;
    QTimer m_speakerTimer;
    TranslationQueue m_translations;
    bool m_translated = false;
    QPointer<TranslationClient> m_translator;  // Once it is loaded for this
    QHash<QString, Phrase> m_translating;
    QString m_translationError;
    QTimer m_slowTimer;
    int m_captionCount = 0;
};

class CaptionService : public QObject {
    Q_OBJECT

public:
    static CaptionService* instance();
    // Stops the speech recognition server. Must run before QApplication is destroyed
    static void shutdown();
    // Why the settings don't allow captions, or translated ones. Empty if nothing is missing
    static QString problem(bool translated);

    std::unique_ptr<CaptionStream> createStream(PlatformType platform, const QString& channelName, bool isLogged = true);

    // Several players can show the same channel, but only one of them writes the log
    bool writesLog(const CaptionStream* stream) const;

    QList<CaptionStream*> streams() const;
    const WhisperClient& whisper() const { return m_whisper; }
    ModelServer& server() { return m_whisper.server(); }
    // How many seconds too late for the picture they arrived, 0 if in time
    ModelStats::Series captionDelays;
    ModelStats::Series translationDelays;

private:
    CaptionService() = default;

    static CaptionService* s_instance;

    WhisperClient m_whisper;
    QList<QPointer<CaptionStream>> m_streams;
    QList<QPointer<CaptionStream>> m_loggedStreams;
    quint32 m_lastId = 0;
};

#endif // CAPTION_SERVICE_H

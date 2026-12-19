#ifndef CAPTION_SERVICE_H
#define CAPTION_SERVICE_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <memory>
#include "core/models/platform_type.h"
#include "player/play_position.h"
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

    PlatformType platform() const { return m_platform; }
    QString channelName() const { return m_channelName; }

    void addSound(const QByteArray& samples, const PlayPosition& position);
    void setPosition(const PlayPosition& position);
    void setTranslated(bool translated);

    // Why there are no captions at the moment, empty if everything works
    QString status() const;

signals:
    // Somebody is still saying it. May change until captionAdded with the same id
    void captionPreviewed(const QString& id, const QString& text);
    void captionAdded(const QString& id, const QString& text);
    // An empty translation means that the text already is in the language, or couldn't be translated
    void captionTranslated(const QString& id, const QString& translation);
    void statusChanged();

private:
    using Signal = void (CaptionStream::*)(const QString& id, const QString& text);
    struct Event {
        PlayPosition position;
        Signal signal;
        QString id;
        QString text;
    };
    struct Phrase {
        PlayPosition position;
        QDateTime time;
    };

    void onTextPreviewed(quint32 stream, const QString& text, qint64 start);
    void onTextRecognized(quint32 stream, const QString& text, const QString& language, qint64 start, int age);
    void onTranslated(const QString& id, const QString& translation);
    void showSlow();
    void show(const Event& event);
    bool isDue(const PlayPosition& position) const;
    PlayPosition positionOf(qint64 milliseconds) const;

    static constexpr int SLOW_SHOWN = 15 * 1000;
    static constexpr double LEAD_IN = 0.2;  // Phrases begin shortly before the speech in them
    static constexpr int KEPT_MARKS = 50;

    const quint32 m_id;
    const PlatformType m_platform;
    const QString m_channelName;
    QPointer<WhisperClient> m_whisper;
    QList<QPair<qint64, PlayPosition>> m_marks;  // Samples whose position doesn't follow from the one before
    PlayPosition m_position;
    QList<Event> m_waiting;  // For the player to reach them
    TranslationQueue m_translations;
    bool m_translated = false;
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

    std::unique_ptr<CaptionStream> createStream(PlatformType platform, const QString& channelName, bool isLogged = true);

    // Several players can show the same channel, but only one of them writes the log
    bool writesLog(const CaptionStream* stream) const;

private:
    CaptionService() = default;

    static CaptionService* s_instance;

    WhisperClient m_whisper;
    QList<QPointer<CaptionStream>> m_loggedStreams;
    quint32 m_lastId = 0;
};

#endif // CAPTION_SERVICE_H

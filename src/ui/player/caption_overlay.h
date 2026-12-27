#ifndef CAPTION_OVERLAY_H
#define CAPTION_OVERLAY_H

#include <QDateTime>
#include <QJsonArray>
#include <QList>
#include <QTimer>
#include <QWidget>
#include <memory>
#include "core/models/platform_type.h"
#include "player/play_position.h"
#include "services/settings_manager.h"

class CaptionStream;

/**
 * Shows what is said in a stream, at the bottom of the player it covers.
 */
class CaptionOverlay : public QWidget {
    Q_OBJECT

public:
    // Only captions of live streams are logged
    CaptionOverlay(PlatformType platform, const QString& channelName, bool isLive, QWidget* parent);
    ~CaptionOverlay() override;

    CaptionMode mode() const { return m_mode; }
    void setMode(CaptionMode mode);
    // Speech is only recognized while the stream plays
    void setPlaying(bool playing);
    // Of the playback. Captions stay until they were said
    void setSpeed(double speed) { m_speed = speed; }
    // After a seek, when everything that was said before is out of date
    void restart();
    // From the player: what will be heard soon, and what is heard now
    void addSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time);
    void setPosition(const PlayPosition& position);
    // Space for the player's controls
    void setBottomMargin(int margin);

    // Shows what is still being said, until addCaption with the same id. Speaker: from 0, -1 if unknown
    void previewCaption(const QString& id, const QString& text, int certain, int speaker = -1);
    // Speaking: ms until it was said completely, at normal speed
    void addCaption(const QString& id, const QString& text, int speaking = 0, int speaker = -1);
    void setTranslation(const QString& id, const QString& translation);
    void setStatus(const QString& status);

signals:
    void soundWanted(bool wanted);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Caption {
        QString id;
        QString text;
        QString translation;
        int speaker = -1;
        int certain = 0;  // Characters of the text that will hardly change any more
        bool finished = false;
        QDateTime spokenAt;       // When it was said completely
        QDateTime hideAt;
        bool translating = false;
        QDateTime translatingEnd;  // Gives up waiting for the translation
    };
    struct Paragraph {
        QString text;
        QColor color;
        int certain = -1;  // The text after it is drawn fainter. -1: none
    };

    struct Block {
        int index;  // In m_captions
        QList<Paragraph> text;
    };

    void updateStream();
    void closeStream();
    void removeOld();
    Caption& captionFor(const QString& id);
    // From now on, until it was said and can be read
    static void show(Caption& caption, const QString& text);
    QList<Paragraph> paragraphs(const Caption& caption) const;
    // The newest first
    QList<Block> shownCaptions() const;
    QFont captionFont() const;
    // Draws above bottom, and returns where the next one can go
    int drawBlock(QPainter& painter, const QList<Paragraph>& paragraphs, int bottom) const;

    bool translates() const { return m_mode == CaptionMode::Translation || m_mode == CaptionMode::Both; }

    static constexpr int SHOWN_CAPTIONS = 2;  // And as many that wait for their translation
    static constexpr int KEPT_CAPTIONS = 10;  // Some may wait for their translation
    static constexpr int TRANSLATION_TIMEOUT = 10 * 1000;

    const PlatformType m_platform;
    const QString m_channelName;
    const bool m_isLive;
    std::unique_ptr<CaptionStream> m_stream;  // Only while it plays and captions are on
    CaptionMode m_mode = CaptionMode::Off;
    bool m_playing = false;
    double m_speed = 1;
    int m_bottomMargin = 0;
    QList<Caption> m_captions;
    QString m_status;
    QTimer m_hideTimer;
    QJsonArray m_traced;  // What was shown last
};

#endif // CAPTION_OVERLAY_H

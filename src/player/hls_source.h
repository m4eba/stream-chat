#ifndef HLS_SOURCE_H
#define HLS_SOURCE_H

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <deque>

class QNetworkReply;

/**
 * Downloads a live HLS stream, segment by segment.
 */
class HlsSource : public QObject {
    Q_OBJECT

public:
    explicit HlsSource(QObject* parent = nullptr);
    ~HlsSource() override;

    // Begins so far behind the newest segment that about this many seconds stay in reserve
    void start(const QUrl& playlist, double reserve);
    void stop();

    // What a reader needs before the next segment, if it didn't read the earlier ones
    QByteArray header() const { return m_header; }

signals:
    // beginsPart: it doesn't continue the previous one. It includes the header then.
    // time: when it was broadcast, invalid if the stream doesn't tell
    void segmentArrived(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time);
    void ended();

private:
    struct Segment {
        qint64 sequence = 0;
        QUrl url;
        QUrl header;
        double duration = 0;
        QDateTime time;
        bool beginsPart = false;
    };
    struct Playlist {
        QList<Segment> segments;
        QUrl variant;  // Set if it only lists other playlists
        bool ended = false;
    };

    static Playlist parse(const QString& text, const QUrl& url);
    void loadPlaylist();
    void onPlaylist(const Playlist& playlist);
    void downloadNext();
    void onDownloaded(const Segment& segment, bool isHeader, bool ok, const QByteArray& data);

    static constexpr int POLL_INTERVAL = 700;
    static constexpr int TIMEOUT = 8000;
    static constexpr int ATTEMPTS = 3;
    static constexpr int RETRY_DELAY = 500;

    QUrl m_playlist;
    double m_reserve = 0;
    QTimer m_pollTimer;
    QPointer<QNetworkReply> m_playlistReply;
    QPointer<QNetworkReply> m_segmentReply;
    std::deque<Segment> m_waiting;
    qint64 m_last = -1;  // Sequence number of the last segment that was queued
    int m_failures = 0;
    bool m_beginsPart = true;
    bool m_complete = false;  // The playlist won't grow any more
    QUrl m_headerUrl;
    QByteArray m_header;
};

#endif // HLS_SOURCE_H

#include "hls_source.h"
#include <QNetworkReply>
#include <QRegularExpression>
#include "core/logging.h"
#include "core/shared_network.h"

HlsSource::HlsSource(QObject* parent)
    : QObject(parent)
{
    m_pollTimer.setSingleShot(true);
    m_pollTimer.setInterval(POLL_INTERVAL);
    connect(&m_pollTimer, &QTimer::timeout, this, &HlsSource::loadPlaylist);
}

HlsSource::~HlsSource()
{
    stop();
}

void HlsSource::start(const QUrl& playlist, double reserve)
{
    stop();
    m_playlist = playlist;
    m_reserve = reserve;
    loadPlaylist();
}

void HlsSource::stop()
{
    m_pollTimer.stop();
    for (const auto& reply : {m_playlistReply, m_segmentReply}) {
        if (!reply) continue;
        reply->disconnect(this);
        reply->abort();
    }
    m_playlistReply.clear();
    m_segmentReply.clear();
    m_waiting.clear();
    m_last = -1;
    m_failures = 0;
    m_beginsPart = true;
    m_complete = false;
    m_headerUrl.clear();
    m_header.clear();
}

void HlsSource::loadPlaylist()
{
    QNetworkRequest request(m_playlist);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    m_playlistReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_playlistReply.clear();
        m_pollTimer.start();
        if (reply->error() == QNetworkReply::NoError)
            onPlaylist(parse(QString::fromUtf8(reply->readAll()), reply->url()));
        else
            qCDebug(lcPlayer) << "[HlsSource] Playlist:" << reply->errorString();
    });
}

HlsSource::Playlist HlsSource::parse(const QString& text, const QUrl& url)
{
    static const QRegularExpression uri("URI=\"([^\"]+)\"");
    Playlist playlist;
    Segment next;
    bool isVariant = false;
    const QStringList lines = text.split('\n');
    for (const QString& untrimmed : lines) {
        const QString line = untrimmed.trimmed();
        const QString value = line.section(':', 1);
        if (line.isEmpty()) continue;
        if (line.startsWith("#EXT-X-MEDIA-SEQUENCE:")) {
            next.sequence = value.toLongLong();
        } else if (line == "#EXT-X-DISCONTINUITY") {
            next.beginsPart = true;
        } else if (line.startsWith("#EXTINF:")) {
            next.duration = value.section(',', 0, 0).toDouble();
        } else if (line.startsWith("#EXT-X-PROGRAM-DATE-TIME:")) {
            next.time = QDateTime::fromString(value, Qt::ISODateWithMs);
        } else if (line.startsWith("#EXT-X-MAP:")) {
            next.header = url.resolved(QUrl(uri.match(line).captured(1)));
        } else if (line.startsWith("#EXT-X-STREAM-INF")) {
            isVariant = true;
        } else if (line == "#EXT-X-ENDLIST") {
            playlist.ended = true;
        } else if (!line.startsWith('#')) {
            if (isVariant) {
                playlist.variant = url.resolved(QUrl(line));
                break;
            }
            next.url = url.resolved(QUrl(line));
            playlist.segments.append(next);
            ++next.sequence;
            // Not every segment has to have one
            if (next.time.isValid()) next.time = next.time.addMSecs(qRound64(1000 * next.duration));
            next.beginsPart = false;
        }
    }
    return playlist;
}

void HlsSource::onPlaylist(const Playlist& playlist)
{
    if (playlist.variant.isValid()) {
        m_playlist = playlist.variant;
        m_pollTimer.start(0);
        return;
    }
    const QList<Segment>& segments = playlist.segments;
    if (segments.isEmpty()) return;

    // At first, after a long interruption, and when the numbers start anew
    if (m_last < 0 || segments.first().sequence > m_last + 1 || segments.last().sequence < m_last) {
        // The newest segment is already some time old, on average half of its duration
        double missing = m_reserve + segments.last().duration / 2;
        int first = segments.size() - 1;
        while (first > 0 && (missing -= segments[first].duration) > 0) --first;
        m_last = segments[first].sequence - 1;
        m_waiting.clear();
        m_beginsPart = true;
    }
    for (const Segment& segment : segments) {
        if (segment.sequence <= m_last) continue;
        m_last = segment.sequence;
        m_waiting.push_back(segment);
    }
    m_complete = playlist.ended;
    if (m_complete) m_pollTimer.stop();
    downloadNext();
}

void HlsSource::downloadNext()
{
    if (m_segmentReply) return;
    if (m_waiting.empty()) {
        if (m_complete) emit ended();
        return;
    }
    const Segment segment = m_waiting.front();
    const bool isHeader = segment.header != m_headerUrl;
    if (isHeader && segment.header.isEmpty()) {
        m_headerUrl.clear();
        m_header.clear();
        m_beginsPart = true;
        return downloadNext();
    }

    QNetworkRequest request(isHeader ? segment.header : segment.url);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    m_segmentReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, segment, isHeader] {
        m_segmentReply.clear();
        const bool ok = reply->error() == QNetworkReply::NoError;
        if (!ok) qCDebug(lcPlayer) << "[HlsSource] Segment:" << reply->errorString();
        onDownloaded(segment, isHeader, ok, reply->readAll());
        if (ok) downloadNext();
        else QTimer::singleShot(RETRY_DELAY, this, &HlsSource::downloadNext);
    });
}

void HlsSource::onDownloaded(const Segment& segment, bool isHeader, bool ok, const QByteArray& data)
{
    // A new playlist can have replaced the queue meanwhile
    const bool isWaiting = !m_waiting.empty() && m_waiting.front().sequence == segment.sequence;
    if (!ok) {
        if (++m_failures < ATTEMPTS) return;
        m_failures = 0;
        if (isWaiting) m_waiting.pop_front();
        m_beginsPart = true;
        return;
    }
    m_failures = 0;
    if (isHeader) {
        m_headerUrl = segment.header;
        m_header = data;
        m_beginsPart = true;
        return;
    }
    if (!isWaiting) return;
    m_waiting.pop_front();
    const bool beginsPart = std::exchange(m_beginsPart, false) || segment.beginsPart;
    emit segmentArrived(beginsPart ? m_header + data : data, segment.duration, beginsPart, segment.time);
}

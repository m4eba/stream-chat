#include "first_timestamp.h"
#include <QSet>
#include <cstring>
#include "media_pointers.h"

namespace {

struct Remaining {
    const char* data;
    qsizetype size;
};

int readRemaining(void* source, uint8_t* target, int size)
{
    auto* remaining = static_cast<Remaining*>(source);
    const int count = int(qMin<qsizetype>(size, remaining->size));
    if (count == 0) return AVERROR_EOF;
    std::memcpy(target, remaining->data, count);
    remaining->data += count;
    remaining->size -= count;
    return count;
}

}  // namespace

std::optional<double> firstTimestamp(const QByteArray& data)
{
    constexpr int BUFFER_SIZE = 32 * 1024;
    constexpr int MAX_PACKETS = 500;

    Remaining remaining{data.constData(), data.size()};
    const Reader reader(avio_alloc_context(static_cast<unsigned char*>(av_malloc(BUFFER_SIZE)), BUFFER_SIZE, 0,
                                           &remaining, readRemaining, nullptr, nullptr));
    AVFormatContext* opened = avformat_alloc_context();
    opened->pb = reader.get();
    if (avformat_open_input(&opened, nullptr, nullptr, nullptr) < 0) return {};  // Frees it
    const Format format(opened);

    std::optional<double> first;
    QSet<int> seen;
    const Packet packet(av_packet_alloc());
    for (int i = 0; i < MAX_PACKETS && av_read_frame(format.get(), packet.get()) >= 0; ++i) {
        const AVStream* stream = format->streams[packet->stream_index];
        const AVMediaType type = stream->codecpar->codec_type;
        if (packet->pts != AV_NOPTS_VALUE && (type == AVMEDIA_TYPE_VIDEO || type == AVMEDIA_TYPE_AUDIO)) {
            const double seconds = packet->pts * av_q2d(stream->time_base);
            if (!seen.contains(packet->stream_index)) first = first ? qMin(*first, seconds) : seconds;
            seen.insert(packet->stream_index);
        }
        av_packet_unref(packet.get());
        if (seen.size() >= 2) break;
    }
    return first;
}

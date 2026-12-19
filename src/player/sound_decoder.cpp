#include "sound_decoder.h"
#include <memory>
#include "core/logging.h"
#include "whisper/whisper_protocol.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
}

namespace {

template <auto Free>
struct Freer {
    template <typename T>
    void operator()(T* pointer) const { Free(&pointer); }
};

void freeReader(AVIOContext** context)
{
    av_freep(&(*context)->buffer);
    avio_context_free(context);
}

using Reader = std::unique_ptr<AVIOContext, Freer<freeReader>>;
using Format = std::unique_ptr<AVFormatContext, Freer<avformat_close_input>>;
using Codec = std::unique_ptr<AVCodecContext, Freer<avcodec_free_context>>;
using Resampler = std::unique_ptr<SwrContext, Freer<swr_free>>;
using Packet = std::unique_ptr<AVPacket, Freer<av_packet_free>>;
using Frame = std::unique_ptr<AVFrame, Freer<av_frame_free>>;

int readPipe(void* pipe, uint8_t* target, int size)
{
    const int count = static_cast<BytePipe*>(pipe)->read(reinterpret_cast<char*>(target), size);
    return count > 0 ? count : AVERROR_EOF;
}

Format openFormat(AVIOContext* reader)
{
    AVFormatContext* format = avformat_alloc_context();
    format->pb = reader;
    format->max_analyze_duration = AV_TIME_BASE / 2;
    if (avformat_open_input(&format, nullptr, nullptr, nullptr) < 0) return nullptr;  // Frees it
    Format opened(format);
    return avformat_find_stream_info(format, nullptr) < 0 ? nullptr : std::move(opened);
}

Codec openCodec(AVFormatContext* format, int& stream)
{
    const AVCodec* decoder = nullptr;
    stream = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (stream < 0) return nullptr;
    Codec codec(avcodec_alloc_context3(decoder));
    avcodec_parameters_to_context(codec.get(), format->streams[stream]->codecpar);
    return avcodec_open2(codec.get(), decoder, nullptr) < 0 ? nullptr : std::move(codec);
}

QByteArray resample(Resampler& resampler, const AVFrame& frame)
{
    if (!resampler) {
        const AVChannelLayout mono = AV_CHANNEL_LAYOUT_MONO;
        SwrContext* created = nullptr;
        swr_alloc_set_opts2(&created, &mono, AV_SAMPLE_FMT_S16, WhisperProtocol::SAMPLE_RATE, &frame.ch_layout,
                            AVSampleFormat(frame.format), frame.sample_rate, 0, nullptr);
        resampler.reset(created);
        if (!created || swr_init(created) < 0) return {};
    }
    QByteArray samples(2 * swr_get_out_samples(resampler.get(), frame.nb_samples), Qt::Uninitialized);
    auto* target = reinterpret_cast<uint8_t*>(samples.data());
    const int count = swr_convert(resampler.get(), &target, int(samples.size()) / 2,
                                  const_cast<const uint8_t**>(frame.extended_data), frame.nb_samples);
    samples.resize(2 * qMax(0, count));
    return samples;
}

}  // namespace

SoundDecoder::SoundDecoder(Handler handler)
    : m_handler(std::move(handler))
    , m_thread(&SoundDecoder::run, this)
{
}

SoundDecoder::~SoundDecoder()
{
    m_pipe.close();
    m_thread.join();
}

void SoundDecoder::run()
{
    constexpr int BUFFER_SIZE = 32 * 1024;
    const Reader reader(avio_alloc_context(static_cast<unsigned char*>(av_malloc(BUFFER_SIZE)), BUFFER_SIZE, 0,
                                           &m_pipe, readPipe, nullptr, nullptr));
    const Format format = openFormat(reader.get());
    int stream = -1;
    const Codec codec = format ? openCodec(format.get(), stream) : nullptr;
    if (!codec) {
        qCDebug(lcPlayer) << "[SoundDecoder] No sound";
        return;
    }
    for (unsigned i = 0; i < format->nb_streams; ++i)
        if (int(i) != stream) format->streams[i]->discard = AVDISCARD_ALL;

    const double timeBase = av_q2d(format->streams[stream]->time_base);
    const Packet packet(av_packet_alloc());
    const Frame frame(av_frame_alloc());
    Resampler resampler;
    while (av_read_frame(format.get(), packet.get()) >= 0) {
        const bool sent = packet->stream_index == stream && avcodec_send_packet(codec.get(), packet.get()) >= 0;
        av_packet_unref(packet.get());
        while (sent && avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
            const double delay = resampler ? swr_get_delay(resampler.get(), 1000000) / 1e6 : 0;
            const QByteArray samples = resample(resampler, *frame);
            if (!samples.isEmpty()) m_handler(samples, frame->best_effort_timestamp * timeBase - delay);
        }
    }
}

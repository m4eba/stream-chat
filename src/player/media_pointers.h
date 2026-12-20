#ifndef MEDIA_POINTERS_H
#define MEDIA_POINTERS_H

#include <memory>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

// Smart pointers for the objects of FFmpeg

template <auto Free>
struct Freer {
    template <typename T>
    void operator()(T* pointer) const { Free(&pointer); }
};

inline void freeReader(AVIOContext** context)
{
    av_freep(&(*context)->buffer);
    avio_context_free(context);
}

using Reader = std::unique_ptr<AVIOContext, Freer<freeReader>>;
using Format = std::unique_ptr<AVFormatContext, Freer<avformat_close_input>>;
using Packet = std::unique_ptr<AVPacket, Freer<av_packet_free>>;

#endif // MEDIA_POINTERS_H

#include "speaker_tracker.h"
#include <QJsonArray>
#include <parakeet_capi.h>
#include <cstdio>
#include "whisper_protocol.h"

using WhisperProtocol::SAMPLE_RATE;

void SpeakerTracker::ContextDeleter::operator()(parakeet_ctx* context) const { parakeet_capi_free(context); }
void SpeakerTracker::StreamDeleter::operator()(parakeet_diar_stream* stream) const
{
    parakeet_capi_diarize_stream_free(stream);
}

std::unique_ptr<SpeakerTracker> SpeakerTracker::load(const QString& model)
{
    auto tracker = std::make_unique<SpeakerTracker>();
    tracker->m_context.reset(parakeet_capi_load(model.toUtf8().constData()));
    if (!tracker->m_context) {
        fprintf(stderr, "Can't load the speaker model: %s\n", parakeet_capi_load_error());
        return nullptr;
    }
    // The first use takes seconds on a GPU, which is better done before there is audio
    Session session;
    tracker->hear(session, std::vector<float>(2 * SAMPLE_RATE, 0.0f), 0);
    return session.stream ? std::move(tracker) : nullptr;
}

QJsonObject SpeakerTracker::hear(Session& session, const std::vector<float>& audio, qint64 skipped)
{
    session.time.skip(skipped);
    if (!session.stream) {
        session.stream.reset(parakeet_capi_diarize_stream_begin_latency(m_context.get(), PARAKEET_DIAR_LATENCY_LOW));
        const qint64 start = session.time.position();
        session.time = {};
        session.time.skip(start);
    }
    session.time.hear(qint64(audio.size()));

    QJsonArray turns;
    const auto toMilliseconds = [&session](double seconds) {
        return session.time.positionOf(qint64(seconds * SAMPLE_RATE)) * 1000 / SAMPLE_RATE;
    };
    const auto add = [&](parakeet_diar_segment* segments, int count) {
        for (int i = 0; i < count; ++i)
            turns.append(QJsonObject{{"speaker", segments[i].speaker}, {"start", toMilliseconds(segments[i].start)},
                                     {"end", toMilliseconds(segments[i].end)}});
        parakeet_capi_free_diar_segments(segments);
    };
    parakeet_diar_segment* segments = nullptr;
    int count = 0;
    if (parakeet_capi_diarize_stream_feed(session.stream.get(), audio.data(), int(audio.size()), 0, &segments, &count)) {
        fprintf(stderr, "Can't tell the speakers apart: %s\n", parakeet_capi_last_error(m_context.get()));
        session.stream.reset();  // Starts again with the next audio
        return {};
    }
    add(segments, count);
    if (parakeet_capi_diarize_stream_active(session.stream.get(), &segments, &count) == 0) add(segments, count);
    return {{"event", "speakers"}, {"turns", turns},
            {"until", toMilliseconds(parakeet_capi_diarize_stream_time(session.stream.get()))}};
}

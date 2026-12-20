#ifndef SPEAKER_TRACKER_H
#define SPEAKER_TRACKER_H

#include <QJsonObject>
#include <QString>
#include <memory>
#include <vector>

struct parakeet_ctx;
struct parakeet_diar_stream;

// Tells the voices in streams apart, with Nvidia's Nemotron Diarization
class SpeakerTracker {
    struct ContextDeleter { void operator()(parakeet_ctx* context) const; };
    struct StreamDeleter { void operator()(parakeet_diar_stream* stream) const; };

public:
    // What it knows about one stream
    struct Session {
        std::unique_ptr<parakeet_diar_stream, StreamDeleter> stream;
        qint64 start = 0;  // Samples since the beginning of the stream
        qint64 position = 0;
    };

    // Null if the model can't be used
    static std::unique_ptr<SpeakerTracker> load(const QString& model);

    // Returns a "speakers" event for the app. Skipped: how many samples were left out before the audio
    QJsonObject hear(Session& session, const std::vector<float>& audio, qint64 skipped);

private:
    std::unique_ptr<parakeet_ctx, ContextDeleter> m_context;
};

#endif // SPEAKER_TRACKER_H

#ifndef NEMOTRON_RECOGNIZER_H
#define NEMOTRON_RECOGNIZER_H

#include "recognizer.h"
#include "streamed_phrase.h"

struct parakeet_ctx;
struct parakeet_stream;

// Nvidia's Nemotron Streaming: made for streams, every word comes shortly after it is said
class NemotronRecognizer final : public Recognizer {
public:
    NemotronRecognizer(const Options& options, EventHandler onEvent);
    ~NemotronRecognizer() override;

private:
    struct NemotronStream;
    struct ContextDeleter { void operator()(parakeet_ctx* context) const; };
    struct SessionDeleter { void operator()(parakeet_stream* session) const; };

    bool load(ggml_backend_dev_t& device) override;
    std::shared_ptr<Stream> createStream() const override;
    void hear(Stream& stream, const std::vector<float>& audio, qint64 skipped) override;

    std::unique_ptr<parakeet_stream, SessionDeleter> beginSession(const QString& language) const;
    void restart(NemotronStream& stream);
    static Text textOf(const NemotronStream& stream, const StreamedPhrase::Phrase& phrase);
    void add(NemotronStream& stream, char* json);

    static constexpr int STEP = WhisperProtocol::SAMPLE_RATE * 32 / 100;  // What the model processes at once
    // Sessions remember all of their text
    static constexpr qint64 MAX_SESSION = qint64(10) * 60 * WhisperProtocol::SAMPLE_RATE;

    std::unique_ptr<parakeet_ctx, ContextDeleter> m_context;
};

#endif // NEMOTRON_RECOGNIZER_H

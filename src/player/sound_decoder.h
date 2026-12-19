#ifndef SOUND_DECODER_H
#define SOUND_DECODER_H

#include <QByteArray>
#include <functional>
#include <thread>
#include "byte_pipe.h"

/**
 * Decodes the sound of a stream for speech recognition, in its own thread.
 */
class SoundDecoder {
public:
    // Gets 16 kHz mono 16-bit samples and the stream's timestamp of the first one.
    // Called in the decoder's thread
    using Handler = std::function<void(const QByteArray& samples, double seconds)>;

    explicit SoundDecoder(Handler handler);
    ~SoundDecoder();

    void write(const QByteArray& data) { m_pipe.write(data); }
    void finish() { m_pipe.finish(); }

private:
    void run();

    BytePipe m_pipe;
    const Handler m_handler;
    std::thread m_thread;  // Last, it uses the others
};

#endif // SOUND_DECODER_H

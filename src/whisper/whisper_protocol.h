#ifndef WHISPER_PROTOCOL_H
#define WHISPER_PROTOCOL_H

#include "local_models/frames.h"

/**
 * Messages between StreamChat and its speech recognition server.
 *
 * Json frames to the server:
 *   {"command": "open", "stream": 1, "language": "auto",   Language code, "auto", or several like "en,ja" that may
 *                                                          be spoken. The same stream again: changes these options
 *    "streaming": true,                                    Whisper: also unfinished phrases
 *    "detection": "auto",                                  Whisper: only recognizes what sounds like speech. "off":
 *                                                          everything that isn't silent. "auto": decides itself
 *    "ignored": false}                                     "auto": starts like "off"
 *   {"command": "translate", "stream": 1, "id": "7",       Whisper: says in English what was said then.
 *    "language": "ja", "start": 61000, "end": 62500}       Only possible for the last minute
 *   {"command": "close", "stream": 1}
 * Audio frames to the server: quint32 stream, then 16 kHz mono 16-bit samples
 *
 * Json frames from the server, besides those in frames.h:
 *   {"event": "text", "stream": 1, "text": "...", "language": "en",
 *    "start": 61000, "end": 62500,                         Its place in the stream's audio, in ms
 *    "sentences": [{"length": 12, "end": 61700}, ...]}     Characters and end of each one in the text
 *   {"event": "preview", "stream": 1, "text": "...", "language": "en", "certain": 12,
 *    "start": 61000, "end": 62000}                         The phrase so far, until its "text".
 *                                                          certain: characters that stayed the same
 *   {"event": "translated", "stream": 1, "id": "7", "text": "..."}   Empty if it wasn't possible
 *   {"event": "speakers", "stream": 1, "until": 63000,     Who spoke until then, if it was started with a
 *    "turns": [{"speaker": 0, "start": 61000,              model for that. The last turns are sent again
 *               "end": 62000}, ...]}                       with another end while somebody still speaks
 *   {"event": "detection", "stream": 1, "ignored": true}   "auto" now works like "off", or no longer
 *   {"event": "heard", "stream": 1, "speech": 0.07,        Whisper, about each second: which share of the last
 *    "tried": 12, "understood": 3, "slow": false}          30 s sounds like speech, null if it isn't known yet.
 *                                                          Phrases it tried to find out whether that is right.
 *                                                          Slow: it couldn't recognize everything
 *   {"event": "slow", "stream": 1}                         Audio was skipped to catch up
 */
namespace WhisperProtocol {

constexpr int SAMPLE_RATE = 16000;

inline void sendAudio(QIODevice* device, quint32 stream, const QByteArray& samples)
{
    QByteArray payload(4, Qt::Uninitialized);
    qToLittleEndian<quint32>(stream, payload.data());
    Frames::send(device, Frames::Type::Audio, payload + samples);
}

// Of an audio frame
inline quint32 streamOf(const Frames::Frame& frame)
{
    return frame.payload.size() < 4 ? 0 : qFromLittleEndian<quint32>(frame.payload.constData());
}

inline QByteArray samplesOf(const Frames::Frame& frame)
{
    return frame.payload.mid(4);
}

}  // namespace WhisperProtocol

#endif // WHISPER_PROTOCOL_H

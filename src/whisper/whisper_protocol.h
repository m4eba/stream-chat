#ifndef WHISPER_PROTOCOL_H
#define WHISPER_PROTOCOL_H

#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

/**
 * Messages between StreamChat and its speech recognition server, over a local
 * socket. A frame is: quint32 size of the rest, quint8 type, payload (little endian).
 *
 * Json frames to the server:
 *   {"command": "open", "stream": 1, "language": "auto"}   Language code, or "auto"
 *   {"command": "close", "stream": 1}
 * Json frames from the server:
 *   {"event": "ready", "device": "..."}                    The model is loaded
 *   {"event": "error", "message": "..."}                   It can't be, the server quits
 *   {"event": "text", "stream": 1, "text": "...", "language": "en", "age": 2300,
 *    "start": 61000, "end": 62500}                         age: ms since it was said. start, end: its
 *                                                          place in the stream's audio, in ms
 *   {"event": "preview", "stream": 1, "text": "...",
 *    "start": 61000, "end": 62000}                         The phrase so far. May change until its
 *                                                          "text", and is left out on slow computers
 *   {"event": "slow", "stream": 1}                         Audio was skipped to catch up
 * Audio frames to the server: quint32 stream, then 16 kHz mono 16-bit samples
 */
namespace WhisperProtocol {

enum class FrameType : quint8 { Json = 1, Audio = 2 };

constexpr int SAMPLE_RATE = 16000;
constexpr quint32 MAX_FRAME_SIZE = 16 * 1024 * 1024;

struct Frame {
    FrameType type = FrameType::Json;
    QByteArray payload;

    QJsonObject json() const { return QJsonDocument::fromJson(payload).object(); }
    quint32 stream() const { return payload.size() < 4 ? 0 : qFromLittleEndian<quint32>(payload.constData()); }
    QByteArray audio() const { return payload.mid(4); }
};

inline void send(QIODevice* device, FrameType type, const QByteArray& payload)
{
    char header[5];
    qToLittleEndian<quint32>(payload.size() + 1, header);
    header[4] = static_cast<char>(type);
    device->write(header, sizeof(header));
    device->write(payload);
}

inline void sendJson(QIODevice* device, const QJsonObject& object)
{
    send(device, FrameType::Json, QJsonDocument(object).toJson(QJsonDocument::Compact));
}

inline void sendAudio(QIODevice* device, quint32 stream, const QByteArray& samples)
{
    QByteArray payload(4, Qt::Uninitialized);
    qToLittleEndian<quint32>(stream, payload.data());
    send(device, FrameType::Audio, payload + samples);
}

// Takes the next frame if it arrived completely
inline bool read(QIODevice* device, Frame& frame)
{
    char header[4];
    if (device->peek(header, sizeof(header)) < qint64(sizeof(header))) return false;
    const quint32 size = qFromLittleEndian<quint32>(header);
    if (size < 1 || size > MAX_FRAME_SIZE) {
        device->close();
        return false;
    }
    if (device->bytesAvailable() < qint64(sizeof(header) + size)) return false;
    device->skip(sizeof(header));
    const QByteArray content = device->read(size);
    frame.type = static_cast<FrameType>(content.at(0));
    frame.payload = content.mid(1);
    return true;
}

}  // namespace WhisperProtocol

#endif // WHISPER_PROTOCOL_H

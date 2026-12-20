#ifndef LOCAL_MODELS_FRAMES_H
#define LOCAL_MODELS_FRAMES_H

#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

/**
 * Messages between StreamChat and its servers for speech recognition and
 * translation, over a local socket. A frame is: quint32 size of the rest, quint8 type, payload
 * (little endian). What the payload means is in whisper/whisper_protocol.h and
 * translation_server/translation_protocol.h. All servers send these Json frames:
 *   {"event": "ready", "device": "...",        The model is loaded. Device: where it runs
 *    "gpuShare": 1.0}                          and how much of it is on the GPU
 *   {"event": "stats", "busy": 1200,           Every second after that. busy: ms that it worked,
 *    "done": 9000, "waiting": 0,               done: ms of audio or tokens, waiting: ms of audio or
 *    "gpuMemoryUsed": 1, "gpuMemoryTotal": 2,  texts. Bytes used by all programs, if it uses a GPU
 *    "gpuMemory": 1, "cpu": 900,               Of the server: bytes on the GPU, ms of CPU time,
 *    "memory": 1, "fileMemory": 1}             bytes of RAM and how many of them are files
 *   {"event": "error", "message": "..."}       It can't be, the server quits
 */
namespace Frames {

enum class Type : quint8 { Json = 1, Audio = 2 };

constexpr quint32 MAX_SIZE = 16 * 1024 * 1024;

struct Frame {
    Type type = Type::Json;
    QByteArray payload;

    QJsonObject json() const { return QJsonDocument::fromJson(payload).object(); }
};

inline void send(QIODevice* device, Type type, const QByteArray& payload)
{
    char header[5];
    qToLittleEndian<quint32>(payload.size() + 1, header);
    header[4] = static_cast<char>(type);
    device->write(header, sizeof(header));
    device->write(payload);
}

inline void sendJson(QIODevice* device, const QJsonObject& object)
{
    send(device, Type::Json, QJsonDocument(object).toJson(QJsonDocument::Compact));
}

// Takes the next frame if it arrived completely
inline bool read(QIODevice* device, Frame& frame)
{
    char header[4];
    if (device->peek(header, sizeof(header)) < qint64(sizeof(header))) return false;
    const quint32 size = qFromLittleEndian<quint32>(header);
    if (size < 1 || size > MAX_SIZE) {
        device->close();
        return false;
    }
    if (device->bytesAvailable() < qint64(sizeof(header) + size)) return false;
    device->skip(sizeof(header));
    const QByteArray content = device->read(size);
    frame.type = static_cast<Type>(content.at(0));
    frame.payload = content.mid(1);
    return true;
}

}  // namespace Frames

#endif // LOCAL_MODELS_FRAMES_H

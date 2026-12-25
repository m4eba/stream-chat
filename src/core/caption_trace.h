#ifndef CAPTION_TRACE_H
#define CAPTION_TRACE_H

#include <QJsonObject>

/**
 * Writes what happens to captions on their way to the screen, to find out where one went
 * wrong. Only if STREAMCHAT_CAPTION_TRACE names a file. Each line is a Json object with
 *   "step": who did it, "at": ms since the first line, "position": seconds of the video
 * and what belongs to the step.
 */
namespace CaptionTrace {

bool isOn();
void setPosition(double seconds);  // That is played now
void write(const QString& step, QJsonObject details);

}  // namespace CaptionTrace

#endif // CAPTION_TRACE_H

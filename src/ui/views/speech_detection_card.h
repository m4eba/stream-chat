#ifndef SPEECH_DETECTION_CARD_H
#define SPEECH_DETECTION_CARD_H

#include <map>
#include "model_status_card.h"

// What the voice detection hears in each stream with captions, and whether it is used there
class SpeechDetectionCard : public StatusCard {
public:
    explicit SpeechDetectionCard(QWidget* parent = nullptr);

    void setColumns(int columns) override;
    void refresh();

private:
    class StreamRow;

    int m_columns = WIDE;
    std::map<quint32, StreamRow*> m_rows;  // By the ID of the CaptionStream
};

#endif // SPEECH_DETECTION_CARD_H

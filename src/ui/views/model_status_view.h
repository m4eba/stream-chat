#ifndef MODEL_STATUS_VIEW_H
#define MODEL_STATUS_VIEW_H

#include <QTimer>
#include "ui/split/pane_view.h"

class ModelServer;
class ModelStatusCard;
class QLabel;
class QProgressBar;
class QVBoxLayout;
class SpeechDetectionCard;
class StatusCard;

// Page with the status of speech detection, speech recognition and translation, one below the other
class ModelStatusView : public PaneView {
    Q_OBJECT

public:
    static constexpr const char* TYPE = "model-status";  // ID of the ViewType

    explicit ModelStatusView(QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void refresh();
    void refreshMemory(const QList<ModelServer*>& servers);

    QVBoxLayout* m_page;
    QList<StatusCard*> m_cards;
    int m_columns = 0;  // Of numbers, depends on the width
    SpeechDetectionCard* m_detection = nullptr;
    ModelStatusCard* m_speech = nullptr;
    ModelStatusCard* m_translation;
    QLabel* m_memoryText;
    QProgressBar* m_memory;
    QLabel* m_punctuality;
    QTimer m_timer;
};

#endif // MODEL_STATUS_VIEW_H

#ifndef MODEL_STATUS_VIEW_H
#define MODEL_STATUS_VIEW_H

#include <QFrame>
#include <QTimer>
#include "ui/split/pane_view.h"

class HistoryChart;
class ModelServer;
class ModelStats;
class QBoxLayout;
class QLabel;
class QProgressBar;

// How one of the servers is doing
class ModelStatusCard : public QFrame {
public:
    struct Texts {
        QString title;
        QString starts;  // When it does
        QString delay;   // What ModelStats::delays measures
        QString speed;   // Unit of ModelStats::speed()
        QString each;     // What has a delay
        QString results;  // Name of ModelStats::results, empty if it isn't interesting
        QString waiting;  // Unit of ModelStats::waiting(), empty for texts
        double speedScale = 1;
        double waitingScale = 1;
        bool measuresFirstWords = false;
    };

    explicit ModelStatusCard(const Texts& texts, QWidget* parent = nullptr);

    void refresh(ModelServer& server);

private:
    // A number with its meaning above it
    QLabel* addNumber(const QString& name, const QString& label);
    void showProcess(const ModelServer& server, const ModelStats& stats);

    const Texts m_texts;
    QLabel* m_state;
    QLabel* m_model;
    QLabel* m_problem;
    QLabel* m_firstWords = nullptr;
    QLabel* m_delay;
    QLabel* m_slowest;
    QLabel* m_speed;
    QLabel* m_load;
    QLabel* m_results = nullptr;
    QLabel* m_waiting;
    QLabel* m_process;
    QLabel* m_running;
    QLabel* m_crashes;
    QLabel* m_gpuMemory;
    QLabel* m_ram;
    QLabel* m_cpu;
    HistoryChart* m_delayChart;
    HistoryChart* m_loadChart;
    int m_cell = 0;  // For the next number
};

// Page with the status of speech recognition and translation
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

    static constexpr int WIDE = 820;  // Enough for both cards next to each other

    QBoxLayout* m_cards;
    ModelStatusCard* m_speech = nullptr;
    ModelStatusCard* m_translation;
    QLabel* m_memoryText;
    QProgressBar* m_memory;
    QLabel* m_punctuality;
    QTimer m_timer;
};

#endif // MODEL_STATUS_VIEW_H

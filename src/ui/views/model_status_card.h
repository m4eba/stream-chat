#ifndef MODEL_STATUS_CARD_H
#define MODEL_STATUS_CARD_H

#include <QFrame>
#include <QList>

class HistoryChart;
class ModelServer;
class ModelStats;
class QBoxLayout;
class QGridLayout;
class QLabel;

// Numbers with their meanings above them, in as many columns as there is space for
class NumberGrid : public QWidget {
public:
    explicit NumberGrid(QWidget* parent = nullptr);

    QLabel* add(const QString& name, const QString& label);
    void setColumns(int columns);

private:
    QGridLayout* m_grid;
    QList<QWidget*> m_numbers;
};

// A row of the page: a title with a state, and what belongs to it
class StatusCard : public QFrame {
public:
    static constexpr int WIDE = 6;  // Columns with which charts are next to each other

    explicit StatusCard(const QString& title, QWidget* parent = nullptr);

    virtual void setColumns(int columns) = 0;

    static QLabel* createLabel(const QString& style, const QString& text = {});
    static QString colored(const char* color, const QString& state);  // With a dot in the color

protected:
    QBoxLayout* m_layout;
    QLabel* m_state;
    QLabel* m_model;
};

// How one of the servers is doing
class ModelStatusCard : public StatusCard {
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

    void setColumns(int columns) override;
    void refresh(ModelServer& server);

private:
    void showProcess(const ModelServer& server, const ModelStats& stats);

    const Texts m_texts;
    QLabel* m_problem;
    NumberGrid* m_numbers;
    QBoxLayout* m_charts;
    NumberGrid* m_processNumbers;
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
};

#endif // MODEL_STATUS_CARD_H

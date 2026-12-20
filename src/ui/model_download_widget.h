#ifndef MODEL_DOWNLOAD_WIDGET_H
#define MODEL_DOWNLOAD_WIDGET_H

#include <QWidget>
#include "local_models/local_model.h"

class QLabel;
class QProgressBar;
class QPushButton;

// Shows whether a local model is there, and downloads it
class ModelDownloadWidget : public QWidget {
    Q_OBJECT

public:
    explicit ModelDownloadWidget(QWidget* parent = nullptr);

    void setModel(const LocalModel& model);

private:
    void refresh();
    void toggle();
    bool isRunning() const;

    LocalModel m_model;
    QPushButton* m_button;
    QProgressBar* m_progress;
    QLabel* m_error;
};

#endif // MODEL_DOWNLOAD_WIDGET_H

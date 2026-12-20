#include "model_download_widget.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>

ModelDownloadWidget::ModelDownloadWidget(QWidget* parent)
    : QWidget(parent)
    , m_button(new QPushButton())
    , m_progress(new QProgressBar())
    , m_error(new QLabel())
{
    m_button->setObjectName("download");
    m_error->setObjectName("downloadError");
    m_error->setWordWrap(true);
    m_error->setStyleSheet("color: #ef4444;");
    m_error->hide();

    auto* row = new QHBoxLayout();
    row->addWidget(m_button);
    row->addWidget(m_progress, 1);
    row->addStretch();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(row);
    layout->addWidget(m_error);

    auto* download = ModelDownload::shared();
    connect(m_button, &QPushButton::clicked, this, &ModelDownloadWidget::toggle);
    connect(download, &ModelDownload::changed, this, &ModelDownloadWidget::refresh);
    connect(download, &ModelDownload::finished, this, [this](const QString& error) {
        m_error->setText(error);
        m_error->setVisible(!error.isEmpty());
    });
}

void ModelDownloadWidget::setModel(const LocalModel& model)
{
    m_model = model;
    m_error->hide();
    refresh();
}

bool ModelDownloadWidget::isRunning() const
{
    const LocalModel* running = ModelDownload::shared()->running();
    return running && running->name == m_model.name;
}

void ModelDownloadWidget::refresh()
{
    const bool running = isRunning();
    m_progress->setVisible(running);
    m_progress->setMaximum(int(m_model.size / 1000));
    m_progress->setValue(running ? int(ModelDownload::shared()->received() / 1000) : 0);

    if (running) m_button->setText("Cancel");
    else if (m_model.isInstalled()) m_button->setText("Installed");
    else m_button->setText(QString("Download %1 MB").arg(qRound(m_model.size / 1e6)));
    // One at a time
    m_button->setEnabled(running || (!m_model.isInstalled() && !ModelDownload::shared()->running()));
}

void ModelDownloadWidget::toggle()
{
    m_error->hide();
    if (isRunning()) ModelDownload::shared()->cancel();
    else ModelDownload::shared()->start(m_model);
}

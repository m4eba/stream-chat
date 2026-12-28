#include "model_status_view.h"
#include <QLabel>
#include <QProgressBar>
#include <QScrollArea>
#include <QVBoxLayout>
#include "local_models/model_server.h"
#include "model_status_card.h"
#include "services/settings_manager.h"
#include "translation/translation_client.h"
#ifdef HAVE_MULTIMEDIA
#include "captions/caption_service.h"
#include "speech_detection_card.h"
#endif

namespace {

QString gigabytes(qint64 bytes)
{
    return QString::number(double(bytes) / (1 << 30), 'f', 1);
}

#ifdef HAVE_MULTIMEDIA
QString punctuality(const QString& what, const ModelStats::Series& delays)
{
    const auto samples = delays.samples();
    if (samples.isEmpty()) return {};
    int late = 0;
    double latest = 0;
    for (const auto& sample : samples) {
        if (sample.value > 0) ++late;
        latest = qMax(latest, sample.value);
    }
    const QString text = QString("%1 of %2 %3 were there in time").arg(samples.size() - late).arg(samples.size()).arg(what);
    return late == 0 ? text : text + QString(", the slowest came %1 too late").arg(QString::number(latest, 'f', 1) + " s");
}
#endif

}  // namespace

ModelStatusView::ModelStatusView(QWidget* parent)
    : PaneView(parent)
{
    auto* area = new QScrollArea();
    area->setObjectName("modelStatusView");
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setStyleSheet("#modelStatusView, #modelStatusPage { background-color: #18181b; }");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(area);

    auto* page = new QWidget();
    page->setObjectName("modelStatusPage");
    auto* layout = new QVBoxLayout(page);
    layout->setSpacing(12);
    m_page = layout;

    m_memoryText = StatusCard::createLabel("color: #c9c9d1; font-size: 12px;");
    m_memoryText->setObjectName("gpuMemory");
    layout->addWidget(m_memoryText);
    m_memory = new QProgressBar();
    m_memory->setTextVisible(false);
    m_memory->setFixedHeight(8);
    m_memory->setRange(0, 1000);
    m_memory->setStyleSheet("QProgressBar { background-color: #1d3550; border: none; border-radius: 4px; }"
                            "QProgressBar::chunk { background-color: #338ced; border-radius: 4px; }");
    layout->addWidget(m_memory);

#ifdef HAVE_MULTIMEDIA
    m_detection = new SpeechDetectionCard();
    m_detection->setAccessibleName("detection");
    layout->addWidget(m_detection);
    ModelStatusCard::Texts speech;
    speech.title = "Speech recognition";
    speech.starts = "It starts with the captions of a stream.";
    speech.delay = "Finished text after";
    speech.speed = "× real time";
    speech.speedScale = 0.001;  // From milliseconds of audio
    speech.each = "phrase";
    speech.waiting = " s of audio";
    speech.waitingScale = 0.001;
    speech.measuresFirstWords = true;
    m_speech = new ModelStatusCard(speech);
    m_speech->setAccessibleName("speech");
    layout->addWidget(m_speech);
    m_cards = {m_detection, m_speech};
#endif
    ModelStatusCard::Texts translation;
    translation.title = "Translation";
    translation.starts = "It starts with the next text to translate.";
    translation.delay = "Translated after";
    translation.speed = " tokens/s";
    translation.each = "request";
    translation.results = "Texts";
    m_translation = new ModelStatusCard(translation);
    m_translation->setAccessibleName("translation");
    layout->addWidget(m_translation);
    m_cards.append(m_translation);

    m_punctuality = StatusCard::createLabel("color: #c9c9d1; font-size: 12px;");
    m_punctuality->setObjectName("punctuality");
    layout->addWidget(m_punctuality);
    layout->addWidget(StatusCard::createLabel("color: #9d9da5; font-size: 11px;",
        "Delays are medians of the last 5 minutes. For speech they begin when the app has the sound of the stream, "
        "which is earlier than you hear it."));
    layout->addStretch();
    area->setWidget(page);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &ModelStatusView::refresh);
}

void ModelStatusView::resizeEvent(QResizeEvent* event)
{
    const int columns = width() >= 860 ? StatusCard::WIDE : width() >= 440 ? 3 : 2;
    if (columns != m_columns) {
        m_columns = columns;
        const int margin = columns == 2 ? 8 : 20;
        m_page->setContentsMargins(margin, 16, margin, 20);
        for (StatusCard* card : std::as_const(m_cards)) card->setColumns(columns);
    }
    PaneView::resizeEvent(event);
}

void ModelStatusView::showEvent(QShowEvent* event)
{
    PaneView::showEvent(event);
    refresh();
    m_timer.start();
}

void ModelStatusView::hideEvent(QHideEvent* event)
{
    m_timer.stop();
    PaneView::hideEvent(event);
}

void ModelStatusView::refresh()
{
    ModelServer& translator = TranslationClient::instance()->server();
    QList<ModelServer*> servers{&translator};
    m_translation->refresh(translator);
    // Then it is a part of speech recognition
    m_translation->setVisible(SettingsManager::instance()->translationBackend() != TranslationBackend::Whisper);

#ifdef HAVE_MULTIMEDIA
    CaptionService* captions = CaptionService::instance();
    servers.append(&captions->server());
    m_detection->refresh();
    m_speech->refresh(captions->server());

    QStringList lines{punctuality("captions", captions->captionDelays),
                      punctuality("translated captions", captions->translationDelays)};
    const bool late = lines.join(' ').contains("too late");
    lines.removeAll(QString());
    if (late) lines.append("A longer buffer of the player gives them more time.");
    m_punctuality->setText(lines.join('\n'));
#endif
    m_punctuality->setVisible(!m_punctuality->text().isEmpty());
    refreshMemory(servers);
}

void ModelStatusView::refreshMemory(const QList<ModelServer*>& servers)
{
    const ModelStats* stats = nullptr;
    for (ModelServer* server : servers)
        if (server->isReady() && server->stats().gpuMemoryTotal() > 0) stats = &server->stats();
    m_memory->setVisible(stats);
    m_memoryText->setVisible(stats);
    if (!stats) return;
    m_memory->setValue(int(1000 * stats->gpuMemoryUsed() / stats->gpuMemoryTotal()));
    m_memoryText->setText(QString("GPU memory: %1 of %2 GB used, by all programs together")
                              .arg(gigabytes(stats->gpuMemoryUsed()), gigabytes(stats->gpuMemoryTotal())));
}

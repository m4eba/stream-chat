#include "model_status_view.h"
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QScrollArea>
#include <cmath>
#include "history_chart.h"
#include "local_models/local_model.h"
#include "local_models/model_server.h"
#include "services/settings_manager.h"
#include "translation/translation_client.h"
#ifdef HAVE_MULTIMEDIA
#include "captions/caption_service.h"
#endif

namespace {

constexpr int COLUMNS = 3;
constexpr int FIRST_NUMBER_ROW = 3;
constexpr qint64 LOAD_SPAN = 30 * 1000;

QString seconds(std::optional<double> value)
{
    return value ? QString::number(*value, 'f', 1) + " s" : QString("–");
}

QString titleOf(const QString& modelPath)
{
    const QString file = QFileInfo(modelPath).fileName();
    for (const LocalModel& model : LocalModel::speechModels())
        if (model.file == file) return model.title();
    return file == LocalModel::translation().file ? LocalModel::translation().title() : file;
}

QString gigabytes(qint64 bytes)
{
    return QString::number(double(bytes) / (1 << 30), 'f', 1);
}

QString megabytes(qint64 bytes)
{
    return bytes > 0 ? QString::number(bytes >> 20) + " MB" : QString("–");
}

QString percent(std::optional<double> share)
{
    return share ? QString::number(qRound(*share * 100)) + " %" : QString("–");
}

QString duration(qint64 milliseconds)
{
    const qint64 minutes = milliseconds / 60000;
    if (minutes == 0) return QString::number(milliseconds / 1000) + " s";
    return minutes < 60 ? QString::number(minutes) + " min"
                        : QString("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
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
    return late == 0 ? text : text + QString(", the slowest came %1 too late").arg(seconds(latest));
}
#endif

QLabel* createLabel(const QString& style, const QString& text = {})
{
    auto* label = new QLabel(text);
    label->setStyleSheet(style + " background: transparent;");
    label->setWordWrap(true);
    return label;
}

}  // namespace

ModelStatusCard::ModelStatusCard(const Texts& texts, QWidget* parent)
    : QFrame(parent)
    , m_texts(texts)
{
    setObjectName("modelStatusCard");
    setStyleSheet("#modelStatusCard { background-color: #1f1f23; border: 1px solid #2f2f35; border-radius: 8px; }");
    auto* layout = new QGridLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setHorizontalSpacing(12);
    layout->setVerticalSpacing(10);
    for (int i = 0; i < COLUMNS; ++i) layout->setColumnStretch(i, 1);

    layout->addWidget(createLabel("color: #efeff1; font-size: 15px; font-weight: 600;", texts.title), 0, 0, 1, 2);
    m_state = createLabel("color: #c9c9d1; font-size: 12px;");
    m_state->setObjectName("state");
    m_state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(m_state, 0, 2);
    m_model = createLabel("color: #9d9da5; font-size: 12px;");
    m_model->setObjectName("model");
    layout->addWidget(m_model, 1, 0, 1, COLUMNS);
    m_problem = createLabel("color: #ffb84d; font-size: 12px;");
    m_problem->setObjectName("problem");
    layout->addWidget(m_problem, 2, 0, 1, COLUMNS);

    if (texts.measuresFirstWords) m_firstWords = addNumber("firstWords", "First words after");
    m_delay = addNumber("delay", texts.delay);
    m_slowest = addNumber("slowest", "90 % within");
    m_speed = addNumber("speed", "Speed");
    m_load = addNumber("load", "Busy (last 30 s)");
    if (!texts.results.isEmpty()) m_results = addNumber("results", texts.results);
    m_waiting = addNumber("waiting", "Waiting");

    m_delayChart = new HistoryChart(texts.delay + ", each " + texts.each, HistoryChart::Style::Columns);
    m_loadChart = new HistoryChart("Busy", HistoryChart::Style::Area);
    int row = layout->rowCount();
    layout->addWidget(m_delayChart, row, 0, 1, COLUMNS);
    layout->addWidget(m_loadChart, row + 1, 0, 1, COLUMNS);

    auto* line = new QFrame();
    line->setFixedHeight(1);
    line->setStyleSheet("background-color: #2f2f35;");
    layout->addWidget(line, row + 2, 0, 1, COLUMNS);
    m_cell = (row + 3 - FIRST_NUMBER_ROW) * COLUMNS;
    m_gpuMemory = addNumber("processGpuMemory", "GPU memory");
    m_ram = addNumber("ram", "RAM");
    m_cpu = addNumber("cpu", "CPU (of one core)");
    m_process = addNumber("process", "Process ID");
    m_running = addNumber("running", "Running for");
    m_crashes = addNumber("crashes", "Crashes");
    layout->setRowStretch(layout->rowCount(), 1);
}

QLabel* ModelStatusCard::addNumber(const QString& name, const QString& label)
{
    auto* box = new QVBoxLayout();
    box->setSpacing(2);
    auto* value = createLabel("color: #efeff1; font-size: 18px; font-weight: 600;", "–");
    value->setObjectName(name);
    value->setWordWrap(false);
    box->addWidget(createLabel("color: #9d9da5; font-size: 11px;", label), 1, Qt::AlignBottom);
    box->addWidget(value);
    static_cast<QGridLayout*>(layout())->addLayout(box, FIRST_NUMBER_ROW + m_cell / COLUMNS, m_cell % COLUMNS);
    ++m_cell;
    return value;
}

void ModelStatusCard::refresh(ModelServer& server)
{
    const ModelStats& stats = server.stats();
    const bool running = server.isReady() || server.isStarting();
    const bool failed = !running && !server.status().isEmpty();
    const char* color = server.isReady() ? "#0aac23" : server.isStarting() ? "#d28e05" : failed ? "#eb6263" : "#71717a";
    const QString state = server.isReady() ? "Ready" : server.isStarting() ? "Starting" : failed ? "Failed" : "Not running";
    m_state->setText(QString("<span style=\"color: %1;\">●</span> %2").arg(color, state));

    QString model = titleOf(running ? server.config().model : server.nextConfig().model);
    if (server.isReady()) model += " · " + stats.device();
    else if (!running && !failed) model += ". " + m_texts.starts;
    m_model->setText(model);

    QStringList problems;
    if (failed) problems.append(server.status());
    if (server.isReady() && stats.gpuShare() > 0 && stats.gpuShare() < 1)
        problems.append(QString("Only %1 % of the model is on the GPU, because too little of its memory was free. "
                                "The rest runs on the CPU, which is slower.").arg(qRound(stats.gpuShare() * 100)));
    if (stats.skips > 0)
        problems.append(QString("Couldn't keep up and skipped audio, %1 times so far.").arg(stats.skips));
    if (server.isReady() && !stats.problem.isEmpty()) problems.append(stats.problem);
    m_problem->setText(problems.join('\n'));
    m_problem->setVisible(!problems.isEmpty());

    if (m_firstWords) m_firstWords->setText(seconds(stats.firstWords.percentile(0.5)));
    m_delay->setText(seconds(stats.delays.percentile(0.5)));
    m_slowest->setText(seconds(stats.delays.percentile(0.9)));
    const auto speed = stats.speed();
    m_speed->setText(speed ? QString::number(qRound(*speed * m_texts.speedScale)) + m_texts.speed : QString("–"));
    m_load->setText(percent(server.isReady() ? stats.averageLoad(LOAD_SPAN) : std::nullopt));
    if (m_results) m_results->setText(QString::number(stats.results));
    m_waiting->setText(server.isReady()
        ? QString::number(std::round(double(stats.waiting()) * m_texts.waitingScale * 10) / 10) + m_texts.waiting
        : QString("–"));

    m_delayChart->setSamples(stats.delays.samples());
    m_loadChart->setSamples(stats.load());
    showProcess(server, stats);
}

void ModelStatusCard::showProcess(const ModelServer& server, const ModelStats& stats)
{
    const bool ready = server.isReady();
    const ModelStats::Memory memory = ready ? stats.memory() : ModelStats::Memory();
    m_gpuMemory->setText(megabytes(memory.gpu));
    m_ram->setText(megabytes(memory.ram));
    m_ram->setToolTip(memory.files > 0 ? megabytes(memory.files) + " of it are copies of files, such as the model. "
                                         "The system can take them back when it needs the memory" : QString());
    m_cpu->setText(percent(ready ? stats.cpuLoad(LOAD_SPAN) : std::nullopt));
    m_process->setText(server.processId() > 0 ? QString::number(server.processId()) : QString("–"));
    m_running->setText(ready ? duration(ModelStats::now() - stats.started()) : QString("–"));
    m_crashes->setText(QString::number(server.crashes()));
}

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
    layout->setContentsMargins(20, 16, 20, 20);
    layout->setSpacing(12);

    m_memoryText = createLabel("color: #c9c9d1; font-size: 12px;");
    m_memoryText->setObjectName("gpuMemory");
    layout->addWidget(m_memoryText);
    m_memory = new QProgressBar();
    m_memory->setTextVisible(false);
    m_memory->setFixedHeight(8);
    m_memory->setRange(0, 1000);
    m_memory->setStyleSheet("QProgressBar { background-color: #1d3550; border: none; border-radius: 4px; }"
                            "QProgressBar::chunk { background-color: #338ced; border-radius: 4px; }");
    layout->addWidget(m_memory);

    m_cards = new QBoxLayout(QBoxLayout::TopToBottom);
    m_cards->setSpacing(12);
#ifdef HAVE_MULTIMEDIA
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
    m_cards->addWidget(m_speech, 1);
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
    m_cards->addWidget(m_translation, 1);
    layout->addLayout(m_cards);

    m_punctuality = createLabel("color: #c9c9d1; font-size: 12px;");
    m_punctuality->setObjectName("punctuality");
    layout->addWidget(m_punctuality);
    layout->addWidget(createLabel("color: #9d9da5; font-size: 11px;",
        "Delays are medians of the last 5 minutes. For speech they begin when the app has the sound of the stream, "
        "which is earlier than you hear it."));
    layout->addStretch();
    area->setWidget(page);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &ModelStatusView::refresh);
}

void ModelStatusView::resizeEvent(QResizeEvent* event)
{
    m_cards->setDirection(width() >= WIDE ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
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

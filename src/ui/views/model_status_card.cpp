#include "model_status_card.h"
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <cmath>
#include "history_chart.h"
#include "local_models/local_model.h"
#include "local_models/model_server.h"

namespace {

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

}  // namespace

NumberGrid::NumberGrid(QWidget* parent)
    : QWidget(parent)
    , m_grid(new QGridLayout(this))
{
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(12);
    m_grid->setVerticalSpacing(10);
}

QLabel* NumberGrid::add(const QString& name, const QString& label)
{
    auto* number = new QWidget();
    auto* box = new QVBoxLayout(number);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(2);
    auto* value = StatusCard::createLabel("color: #efeff1; font-size: 18px; font-weight: 600;", "–");
    value->setObjectName(name);
    value->setWordWrap(false);
    box->addWidget(StatusCard::createLabel("color: #9d9da5; font-size: 11px;", label), 1, Qt::AlignBottom);
    box->addWidget(value);
    m_numbers.append(number);
    return value;
}

void NumberGrid::setColumns(int columns)
{
    for (int i = 0; i < m_grid->columnCount(); ++i) m_grid->setColumnStretch(i, 0);
    for (int i = 0; i < columns; ++i) m_grid->setColumnStretch(i, 1);
    for (int i = 0; i < m_numbers.size(); ++i) {
        m_grid->removeWidget(m_numbers[i]);
        m_grid->addWidget(m_numbers[i], i / columns, i % columns);
    }
}

StatusCard::StatusCard(const QString& title, QWidget* parent)
    : QFrame(parent)
    , m_layout(new QVBoxLayout(this))
{
    setObjectName("modelStatusCard");
    setStyleSheet("#modelStatusCard { background-color: #1f1f23; border: 1px solid #2f2f35; border-radius: 8px; }"
                  "#modelStatusCard .QWidget { background: transparent; }");  // Otherwise they have the one of the window
    m_layout->setContentsMargins(16, 14, 16, 14);
    m_layout->setSpacing(10);

    auto* header = new QHBoxLayout();
    header->addWidget(createLabel("color: #efeff1; font-size: 15px; font-weight: 600;", title), 1);
    m_state = createLabel("color: #c9c9d1; font-size: 12px;");
    m_state->setObjectName("state");
    m_state->setWordWrap(false);
    header->addWidget(m_state);
    m_layout->addLayout(header);
    m_model = createLabel("color: #9d9da5; font-size: 12px;");
    m_model->setObjectName("model");
    m_layout->addWidget(m_model);
}

QLabel* StatusCard::createLabel(const QString& style, const QString& text)
{
    auto* label = new QLabel(text);
    label->setStyleSheet(style + " background: transparent;");
    label->setWordWrap(true);
    return label;
}

QString StatusCard::colored(const char* color, const QString& state)
{
    return QString("<span style=\"color: %1;\">●</span> %2").arg(color, state);
}

ModelStatusCard::ModelStatusCard(const Texts& texts, QWidget* parent)
    : StatusCard(texts.title, parent)
    , m_texts(texts)
{
    m_problem = createLabel("color: #ffb84d; font-size: 12px;");
    m_problem->setObjectName("problem");
    m_layout->addWidget(m_problem);

    m_numbers = new NumberGrid();
    if (texts.measuresFirstWords) m_firstWords = m_numbers->add("firstWords", "First words after");
    m_delay = m_numbers->add("delay", texts.delay);
    m_slowest = m_numbers->add("slowest", "90 % within");
    m_speed = m_numbers->add("speed", "Speed");
    m_load = m_numbers->add("load", "Busy (last 30 s)");
    if (!texts.results.isEmpty()) m_results = m_numbers->add("results", texts.results);
    m_waiting = m_numbers->add("waiting", "Waiting");
    m_layout->addWidget(m_numbers);

    m_delayChart = new HistoryChart(texts.delay + ", each " + texts.each, HistoryChart::Style::Columns);
    m_loadChart = new HistoryChart("Busy", HistoryChart::Style::Area);
    m_charts = new QBoxLayout(QBoxLayout::TopToBottom);
    m_charts->setSpacing(12);
    m_charts->addWidget(m_delayChart, 1);
    m_charts->addWidget(m_loadChart, 1);
    m_layout->addLayout(m_charts);

    auto* line = new QFrame();
    line->setFixedHeight(1);
    line->setStyleSheet("background-color: #2f2f35;");
    m_layout->addWidget(line);
    m_processNumbers = new NumberGrid();
    m_gpuMemory = m_processNumbers->add("processGpuMemory", "GPU memory");
    m_ram = m_processNumbers->add("ram", "RAM");
    m_cpu = m_processNumbers->add("cpu", "CPU (of one core)");
    m_process = m_processNumbers->add("process", "Process ID");
    m_running = m_processNumbers->add("running", "Running for");
    m_crashes = m_processNumbers->add("crashes", "Crashes");
    m_layout->addWidget(m_processNumbers);
}

void ModelStatusCard::setColumns(int columns)
{
    m_numbers->setColumns(columns);
    m_processNumbers->setColumns(columns);
    m_charts->setDirection(columns >= WIDE ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

void ModelStatusCard::refresh(ModelServer& server)
{
    const ModelStats& stats = server.stats();
    const bool running = server.isReady() || server.isStarting();
    const bool failed = !running && !server.status().isEmpty();
    const char* color = server.isReady() ? "#0aac23" : server.isStarting() ? "#d28e05" : failed ? "#eb6263" : "#71717a";
    const QString state = server.isReady() ? "Ready" : server.isStarting() ? "Starting" : failed ? "Failed" : "Not running";
    m_state->setText(colored(color, state));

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

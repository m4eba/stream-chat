#include "speech_detection_card.h"
#include <QBoxLayout>
#include <QLabel>
#include <QPushButton>
#include "captions/caption_service.h"
#include "history_chart.h"
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "ui/app_menu.h"
#include "ui/player/speech_menus.h"
#include "whisper/speech_detection.h"

namespace {

constexpr const char* GREEN = "#0aac23";
constexpr const char* AMBER = "#d28e05";
constexpr const char* GRAY = "#71717a";
constexpr qint64 SHOWN = 30 * 1000;  // Then a number is too old, for example of a paused stream

}  // namespace

class SpeechDetectionCard::StreamRow : public QWidget {
public:
    explicit StreamRow(const CaptionStream& stream)
        : m_layout(new QBoxLayout(QBoxLayout::LeftToRight, this))
    {
        setObjectName("detectionStream");
        m_layout->setContentsMargins(0, 0, 0, 0);
        m_layout->setSpacing(12);

        auto* texts = new QVBoxLayout();
        texts->setSpacing(6);
        auto* header = new QHBoxLayout();
        header->addWidget(createLabel("color: #efeff1; font-size: 13px; font-weight: 600;",
                                      stream.channelName() + " · " + platformDisplayName(stream.platform())), 1);
        auto* change = new QPushButton("Change");
        change->setObjectName("changeDetection");
        change->setCursor(Qt::PointingHandCursor);
        change->setToolTip("How speech is detected in this channel, and which languages are spoken");
        change->setStyleSheet("QPushButton { background-color: #2f2f35; color: #efeff1; border: none; border-radius: 4px;"
                              " padding: 4px 10px; font-size: 12px; } QPushButton:hover { background-color: #3a3a44; }"
                              "QPushButton::menu-indicator { image: none; width: 0; }");
        auto* menu = new AppMenu(change);
        addSpeechMenus(menu, stream.platform(), stream.channelName());
        change->setMenu(menu);
        header->addWidget(change);
        texts->addLayout(header);

        m_state = createLabel("color: #c9c9d1; font-size: 12px;");
        m_state->setObjectName("detectionState");
        texts->addWidget(m_state);
        m_numbers = new NumberGrid();
        m_speech = m_numbers->add("speechHeard", "Speech heard (last 30 s)");
        m_understood = m_numbers->add("understood", "Whisper understood");
        m_understood->setToolTip("Of the last phrases that Whisper tried to find out whether the detection is right");
        m_numbers->setColumns(2);
        texts->addWidget(m_numbers);
        texts->addStretch();
        m_layout->addLayout(texts, 1);

        m_chart = new HistoryChart("Speech heard", HistoryChart::Style::Area);
        m_layout->addWidget(m_chart, 1);
    }

    void setColumns(int columns)
    {
        m_layout->setDirection(columns >= WIDE ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    }

    void refresh(const WhisperClient::Options& options, const WhisperClient::Detection& detection)
    {
        const auto samples = detection.speech.samples();
        const bool isKnown = !samples.isEmpty() && samples.last().time >= ModelStats::now() - SHOWN;
        const double speech = isKnown ? samples.last().value : 1;
        const QString filtered = "Whisper only gets what sounds like speech.";
        const QString everything = "Whisper gets everything that isn't silent.";
        if (options.detection == "on") m_state->setText(colored(GREEN, "On. " + filtered));
        else if (options.detection == "off") m_state->setText(colored(GRAY, "Off. " + everything));
        else if (options.ignored) m_state->setText(colored(AMBER, "Automatic, now off: it missed speech here. " + everything));
        else if (speech < SpeechDetection::HEARS_NOBODY && detection.slow)
            m_state->setText(colored(AMBER, "Automatic, now on. It hears almost nobody, but Whisper is too slow to get "
                                            "everything. A smaller speech model can help, or choosing the spoken languages."));
        else m_state->setText(colored(GREEN, "Automatic, now on. " + (speech >= SpeechDetection::HEARS_NOBODY ? filtered
                                  : "It hears almost nobody, so Whisper tries a piece of the sound now and then.")));

        m_speech->setText(isKnown ? QString::number(qRound(speech * 100)) + " %" : QString("–"));
        m_understood->setText(detection.tried > 0 ? QString("%1 of %2").arg(detection.understood).arg(detection.tried)
                                                  : QString("–"));
        m_chart->setSamples(samples);
    }

private:
    QBoxLayout* m_layout;
    QLabel* m_state;
    NumberGrid* m_numbers;
    QLabel* m_speech;
    QLabel* m_understood;
    HistoryChart* m_chart;
};

SpeechDetectionCard::SpeechDetectionCard(QWidget* parent)
    : StatusCard("Speech detection", parent)
{
}

void SpeechDetectionCard::setColumns(int columns)
{
    m_columns = columns;
    for (const auto& [id, row] : m_rows) row->setColumns(columns);
}

void SpeechDetectionCard::refresh()
{
    CaptionService* captions = CaptionService::instance();
    const LocalModel& model = LocalModel::speech(SettingsManager::instance()->speechModel());
    const bool isUsed = !model.isStreaming();  // The others find speech themselves
    const bool isReady = isUsed && captions->server().isReady();
    m_state->setText(isReady ? colored(GREEN, "Ready") : colored(GRAY, isUsed ? "Not running" : "Not used"));
    m_model->setText(!isUsed ? model.title() + " doesn't need it, only Whisper models do."
                     : isReady ? "Silero VAD · CPU" : "Silero VAD. It starts with the captions of a stream.");

    std::map<quint32, StreamRow*> before;
    before.swap(m_rows);
    const QList<CaptionStream*> streams = isReady ? captions->streams() : QList<CaptionStream*>();
    for (const CaptionStream* stream : streams) {
        StreamRow*& row = m_rows[stream->id()];
        const auto known = before.find(stream->id());
        if (known != before.end()) {
            row = known->second;
            before.erase(known);
        } else {
            row = new StreamRow(*stream);
            row->setColumns(m_columns);
            m_layout->addWidget(row);
        }
        row->refresh(captions->whisper().options(stream->id()), captions->whisper().detection(stream->id()));
    }
    for (const auto& [id, row] : before) {
        row->hide();
        row->deleteLater();
    }
}

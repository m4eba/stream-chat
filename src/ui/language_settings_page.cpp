#include "language_settings_page.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include "local_models/local_model.h"
#include "model_download_widget.h"
#include "services/chat_tab_manager.h"
#include "translation/translation_models.h"
#include "views/model_status_view.h"

namespace {

constexpr TranslationBackend BACKENDS[] = {TranslationBackend::OpenAiApi, TranslationBackend::ClaudeApi,
                                           TranslationBackend::CodexCli, TranslationBackend::ClaudeCodeCli,
                                           TranslationBackend::Local, TranslationBackend::Whisper};

QString hintFor(TranslationBackend backend)
{
    switch (backend) {
        case TranslationBackend::OpenAiApi:
        case TranslationBackend::ClaudeApi:
            return "Fastest. Billed for every message and caption: smaller models cost much less and answer sooner.";
        case TranslationBackend::CodexCli:
            return "Runs \"codex exec\" with your Codex login. Takes some seconds longer than the API.";
        case TranslationBackend::ClaudeCodeCli:
            return "Runs \"claude -p\" with your Claude Code login. Takes some seconds longer than the API.";
        case TranslationBackend::Local:
            break;
        case TranslationBackend::Whisper:
            return "Free, and needs no other model. Translates only to English and only what is said in streams, "
                   "not chats. Makes more mistakes than the others.";
    }
    return {};
}

void select(QComboBox* combo, const QVariant& data)
{
    combo->setCurrentIndex(qMax(0, combo->findData(data)));
}

}  // namespace

LanguageSettingsPage::LanguageSettingsPage(QWidget* parent)
    : QScrollArea(parent)
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget();
    auto* layout = new QVBoxLayout(content);
    layout->addWidget(createCaptionGroup());
    layout->addWidget(createSpeechGroup());
    layout->addWidget(createTranslationGroup());
    layout->addWidget(createLogGroup());
    layout->addWidget(createStatusGroup());
    layout->addStretch();
    setWidget(content);
}

QWidget* LanguageSettingsPage::createCaptionGroup()
{
    auto* group = new QGroupBox("Captions in Streams");
    auto* layout = new QFormLayout(group);

    m_modeCombo = new QComboBox();
    m_modeCombo->setObjectName("captionMode");
    m_modeCombo->setToolTip("The CC button of each stream changes it while watching");
    m_modeCombo->addItem("Off", static_cast<int>(CaptionMode::Off));
    m_modeCombo->addItem("Transcribed", static_cast<int>(CaptionMode::Original));
    m_modeCombo->addItem("Translated", static_cast<int>(CaptionMode::Translation));
    m_modeCombo->addItem("Transcribed and translated", static_cast<int>(CaptionMode::Both));
    layout->addRow("New Streams Show:", m_modeCombo);

    m_sizeCombo = new QComboBox();
    m_sizeCombo->setObjectName("captionSize");
    m_sizeCombo->addItem("Small", static_cast<int>(CaptionSize::Small));
    m_sizeCombo->addItem("Normal", static_cast<int>(CaptionSize::Normal));
    m_sizeCombo->addItem("Large", static_cast<int>(CaptionSize::Large));
    layout->addRow("Size:", m_sizeCombo);

    m_lingerSpin = new QDoubleSpinBox();
    m_lingerSpin->setObjectName("captionLinger");
    m_lingerSpin->setRange(0, 10);
    m_lingerSpin->setSingleStep(0.5);
    m_lingerSpin->setDecimals(1);
    m_lingerSpin->setSuffix(" s");
    m_lingerSpin->setToolTip("Captions are shown while they are spoken, and for this long after it. "
                             "Late ones always stay long enough to read them.");
    layout->addRow("Hide After Speech:", m_lingerSpin);

    addColorChoice(layout, "Transcribed Text:", "captionColor", m_color);
    addColorChoice(layout, "Translated Text:", "captionTranslationColor", m_translationColor);
    addColorChoice(layout, "Background:", "captionBackground", m_background, createOpacitySlider());
    return group;
}

QWidget* LanguageSettingsPage::createSpeechGroup()
{
    auto* group = new QGroupBox("Speech Recognition (on this computer)");
    auto* layout = new QFormLayout(group);

    m_speechModelCombo = new QComboBox();
    m_speechModelCombo->setObjectName("speechModel");
    for (const LocalModel& model : LocalModel::speechModels())
        m_speechModelCombo->addItem(model.description, model.name);
    layout->addRow("Model:", m_speechModelCombo);
    m_speechDownload = new ModelDownloadWidget();
    m_speechDownload->setObjectName("speechModelDownload");
    layout->addRow("", m_speechDownload);

    m_streamingCombo = new QComboBox();
    m_streamingCombo->setObjectName("speechStreaming");
    m_streamingCombo->addItem("While somebody speaks (streaming)", true);
    m_streamingCombo->addItem("After each phrase, needs less computing", false);
    layout->addRow("Recognize:", m_streamingCombo);

    m_speechLanguageCombo = new QComboBox();
    m_speechLanguageCombo->setObjectName("speechLanguage");
    for (const QString& code : SettingsManager::languageCodes())
        m_speechLanguageCombo->addItem(SettingsManager::languageName(code), code);
    m_speechLanguageCombo->model()->sort(0);
    m_speechLanguageCombo->insertItem(0, "Detect automatically", "auto");
    m_speechLanguageCombo->setToolTip("The menus of a player choose others for its channel, also several");
    layout->addRow("Spoken Language:", m_speechLanguageCombo);

    m_detectionCombo = new QComboBox();
    m_detectionCombo->setObjectName("speechDetection");
    m_detectionCombo->addItem("Automatic", static_cast<int>(SpeechDetectionMode::Automatic));
    m_detectionCombo->addItem("On, recognize only what sounds like speech", static_cast<int>(SpeechDetectionMode::On));
    m_detectionCombo->addItem("Off, for noisy streams", static_cast<int>(SpeechDetectionMode::Off));
    m_detectionCombo->setToolTip("Speech is hard to detect in noisy places. Automatic turns the detection off where it "
                                 "misses speech.\nThe menus of a player choose another one for its channel.");
    layout->addRow("Speech Detection:", m_detectionCombo);

    m_gpuCheck = new QCheckBox("Use the GPU if possible");
    m_gpuCheck->setObjectName("speechUsesGpu");
    layout->addRow("", m_gpuCheck);

    m_speakersCheck = new QCheckBox("Give each speaker a color (needs the GPU)");
    m_speakersCheck->setObjectName("speakerColors");
    m_speakersCheck->setToolTip("Translations have the color of their speaker too. The first one has that of transcribed text.\n"
                                "Saved captions get \"Speaker 1:\" and so on.\n"
                                "Works best with few people who don't talk at the same time.");
    layout->addRow("", m_speakersCheck);
    m_speakersDownload = new ModelDownloadWidget();
    m_speakersDownload->setObjectName("speakersDownload");
    m_speakersDownload->setModel(LocalModel::speakers());
    layout->addRow("", m_speakersDownload);

    connect(m_gpuCheck, &QCheckBox::toggled, this, &LanguageSettingsPage::showSpeakers);
    connect(m_speakersCheck, &QCheckBox::toggled, this, &LanguageSettingsPage::showSpeakers);
    connect(m_speechModelCombo, &QComboBox::currentIndexChanged, this, &LanguageSettingsPage::showSpeechModel);
    return group;
}

QWidget* LanguageSettingsPage::createTranslationGroup()
{
    auto* group = new QGroupBox("Translation (streams and chats)");
    auto* layout = new QFormLayout(group);
    m_translationLayout = layout;

    m_languageCombo = new QComboBox();
    m_languageCombo->setObjectName("translationLanguage");
    m_languageCombo->addItems(SettingsManager::languageNames());
    layout->addRow("Translate To:", m_languageCombo);

    m_backendCombo = new QComboBox();
    m_backendCombo->setObjectName("translationBackend");
    m_backendCombo->addItem("ChatGPT (OpenAI API)", static_cast<int>(TranslationBackend::OpenAiApi));
    m_backendCombo->addItem("Claude (Anthropic API)", static_cast<int>(TranslationBackend::ClaudeApi));
    m_backendCombo->addItem("Codex (command line)", static_cast<int>(TranslationBackend::CodexCli));
    m_backendCombo->addItem("Claude Code (command line)", static_cast<int>(TranslationBackend::ClaudeCodeCli));
    m_backendCombo->addItem("Hy-MT3 (on this computer)", static_cast<int>(TranslationBackend::Local));
    m_backendCombo->addItem("Whisper (speech to English only)", static_cast<int>(TranslationBackend::Whisper));
    layout->addRow("Service:", m_backendCombo);

    m_modelCombo = new QComboBox();
    m_modelCombo->setObjectName("translationModel");
    m_modelCombo->setEditable(true);
    layout->addRow("Model:", m_modelCombo);

    m_keyEdit = new QLineEdit();
    m_keyEdit->setObjectName("translationKey");
    m_keyEdit->setEchoMode(QLineEdit::Password);
    layout->addRow("API Key:", m_keyEdit);

    m_translationDownload = new ModelDownloadWidget();
    m_translationDownload->setObjectName("translationModelDownload");
    m_translationDownload->setModel(LocalModel::translation());
    layout->addRow("Model:", m_translationDownload);
    m_translationGpuCheck = new QCheckBox("Use the GPU if possible");
    m_translationGpuCheck->setObjectName("translationUsesGpu");
    layout->addRow("", m_translationGpuCheck);

    m_backendHint = new QLabel();
    m_backendHint->setWordWrap(true);
    m_backendHint->setStyleSheet("color: gray;");
    layout->addRow("", m_backendHint);

    connect(m_backendCombo, &QComboBox::currentIndexChanged, this, [this] {
        rememberBackend();
        showBackend(static_cast<TranslationBackend>(m_backendCombo->currentData().toInt()));
    });
    m_translationModels = new TranslationModels(this);
    connect(m_keyEdit, &QLineEdit::editingFinished, this,
            [this] { m_translationModels->update(m_shownBackend, m_keyEdit->text()); });
    connect(m_translationModels, &TranslationModels::updated, this, [this](TranslationBackend backend) {
        if (backend == m_shownBackend) showModels(m_modelCombo->currentText());
    });
    return group;
}

QWidget* LanguageSettingsPage::createLogGroup()
{
    auto* group = new QGroupBox("Logging");
    auto* layout = new QVBoxLayout(group);

    m_logCheck = new QCheckBox("Save captions and their translations");
    m_logCheck->setObjectName("transcriptLogging");
    layout->addWidget(m_logCheck);

    m_logPathEdit = new QLineEdit();
    m_logPathEdit->setObjectName("transcriptLogPath");
    m_logPathEdit->setPlaceholderText("Log directory...");
    auto* browseButton = new QPushButton("Browse...");
    auto* pathLayout = new QHBoxLayout();
    pathLayout->addWidget(m_logPathEdit, 1);
    pathLayout->addWidget(browseButton);
    layout->addLayout(pathLayout);

    connect(browseButton, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "Select Log Directory");
        if (!dir.isEmpty()) m_logPathEdit->setText(dir);
    });
    return group;
}

QWidget* LanguageSettingsPage::createStatusGroup()
{
    auto* group = new QGroupBox("Model Status");
    auto* layout = new QHBoxLayout(group);

    auto* description = new QLabel("Speed, delay and memory of speech recognition and translation");
    description->setWordWrap(true);
    layout->addWidget(description, 1);

    auto* button = new QPushButton("Open Tab");
    button->setObjectName("openModelStatus");
    layout->addWidget(button);
    connect(button, &QPushButton::clicked, description, [description] {
        ChatTabManager::instance()->openView({ModelStatusView::TYPE, {}, {}});
        description->setText("The tab is open behind this window");
    });
    return group;
}

void LanguageSettingsPage::addColorChoice(QFormLayout* layout, const QString& label, const QString& name,
                                          ColorChoice& choice, QWidget* beside)
{
    choice.button = new QPushButton();
    choice.button->setObjectName(name);
    choice.button->setFixedSize(60, 22);
    auto* row = new QHBoxLayout();
    row->addWidget(choice.button);
    if (beside) row->addWidget(beside);
    row->addStretch();
    layout->addRow(label, row);
    connect(choice.button, &QPushButton::clicked, this, [this, &choice] {
        const QColor color = QColorDialog::getColor(choice.color, this, "Choose Color");
        if (color.isValid()) setColor(choice, color);
    });
}

QWidget* LanguageSettingsPage::createOpacitySlider()
{
    auto* widget = new QWidget();
    widget->setToolTip("Opacity of the background");
    widget->setStyleSheet(
        "QWidget { background: transparent; }"
        "QSlider::groove:horizontal { background: #808088; height: 4px; border-radius: 2px; }"
        "QSlider::sub-page:horizontal { background: #9147ff; border-radius: 2px; }"
        "QSlider::handle:horizontal { background: white; border: 1px solid #888; width: 12px; margin: -5px 0; border-radius: 7px; }");
    auto* layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    m_opacitySlider = new QSlider(Qt::Horizontal);
    m_opacitySlider->setObjectName("captionOpacity");
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setPageStep(10);
    m_opacitySlider->setFixedWidth(160);
    layout->addWidget(m_opacitySlider);
    auto* percent = new QLabel("0% opaque");
    connect(m_opacitySlider, &QSlider::valueChanged, percent,
            [percent](int value) { percent->setText(QString("%1% opaque").arg(value)); });
    layout->addWidget(percent);
    return widget;
}

void LanguageSettingsPage::setColor(ColorChoice& choice, const QColor& color)
{
    choice.color = color;
    choice.button->setStyleSheet(QString("background-color: %1; border: 1px solid #888; border-radius: 4px;").arg(color.name()));
}

void LanguageSettingsPage::showSpeechModel()
{
    const LocalModel model = LocalModel::speech(m_speechModelCombo->currentData().toString());
    m_speechDownload->setModel(model);
    m_streamingCombo->setEnabled(!model.isStreaming());
    m_detectionCombo->setEnabled(!model.isStreaming());
    m_streamingCombo->setToolTip(model.isStreaming() ? "This model always recognizes word by word" : "");
    showHint();
}

void LanguageSettingsPage::showHint()
{
    const LocalModel model = LocalModel::speech(m_speechModelCombo->currentData().toString());
    if (m_shownBackend == TranslationBackend::Whisper && !model.translates())
        m_backendHint->setText(model.title() + " can't translate. Choose Whisper Medium or a smaller one as the "
                                               "model for speech recognition, or another service.");
    else m_backendHint->setText(hintFor(m_shownBackend));
    m_backendHint->setVisible(!m_backendHint->text().isEmpty());
}

void LanguageSettingsPage::showSpeakers()
{
    m_speakersCheck->setEnabled(m_gpuCheck->isChecked());
    m_speakersDownload->setVisible(m_gpuCheck->isChecked() && m_speakersCheck->isChecked());
}

void LanguageSettingsPage::rememberBackend()
{
    m_models[m_shownBackend] = m_modelCombo->currentText();
    m_keys[m_shownBackend] = m_keyEdit->text();
}

void LanguageSettingsPage::showModels(const QString& chosen)
{
    m_modelCombo->clear();
    m_modelCombo->addItems(SettingsManager::instance()->suggestedTranslationModels(m_shownBackend));
    m_modelCombo->setCurrentText(chosen);
}

void LanguageSettingsPage::showBackend(TranslationBackend backend)
{
    m_shownBackend = backend;
    showModels(m_models.value(backend));
    const QString keyVariable = SettingsManager::translationKeyVariable(backend);
    m_keyEdit->setText(m_keys.value(backend));
    m_keyEdit->setPlaceholderText("From $" + keyVariable + " if empty");
    m_translationModels->update(backend, m_keys.value(backend));

    const bool local = backend == TranslationBackend::Local;
    const auto setRowVisible = [this](QWidget* field, bool visible) {
        if (QWidget* label = m_translationLayout->labelForField(field)) label->setVisible(visible);
        field->setVisible(visible);
    };
    const bool whisper = backend == TranslationBackend::Whisper;
    setRowVisible(m_languageCombo, !whisper);
    setRowVisible(m_modelCombo, !local && !whisper);
    setRowVisible(m_keyEdit, !keyVariable.isEmpty());
    setRowVisible(m_translationDownload, local);
    setRowVisible(m_translationGpuCheck, local);
    showHint();
}

void LanguageSettingsPage::load()
{
    const auto* settings = SettingsManager::instance();
    select(m_modeCombo, static_cast<int>(settings->captionMode()));
    select(m_sizeCombo, static_cast<int>(settings->captionSize()));
    m_lingerSpin->setValue(settings->captionLinger());
    setColor(m_color, settings->captionColor());
    setColor(m_translationColor, settings->captionTranslationColor());
    setColor(m_background, settings->captionBackground());
    m_opacitySlider->setValue(settings->captionOpacity());

    select(m_speechModelCombo, settings->speechModel());
    select(m_speechLanguageCombo, settings->speechLanguage());
    select(m_detectionCombo, static_cast<int>(settings->speechDetection()));
    m_gpuCheck->setChecked(settings->speechUsesGpu());
    select(m_streamingCombo, settings->speechStreaming());
    m_speakersCheck->setChecked(settings->speakerColors());
    showSpeakers();
    showSpeechModel();

    // One that isn't in the list, such as that of the system, stays until another one is chosen
    const QString language = settings->translationLanguage();
    if (m_languageCombo->findText(language, Qt::MatchFixedString) < 0) m_languageCombo->insertItem(0, language);
    m_languageCombo->setCurrentIndex(m_languageCombo->findText(language, Qt::MatchFixedString));
    for (TranslationBackend backend : BACKENDS) {
        m_models[backend] = settings->translationModel(backend);
        m_keys[backend] = settings->translationApiKey(backend);
    }
    {
        const QSignalBlocker blocker(m_backendCombo);
        select(m_backendCombo, static_cast<int>(settings->translationBackend()));
    }
    showBackend(settings->translationBackend());
    m_translationGpuCheck->setChecked(settings->translationUsesGpu());

    m_logCheck->setChecked(settings->enableTranscriptLogging());
    m_logPathEdit->setText(settings->transcriptLogPath());
}

void LanguageSettingsPage::save()
{
    auto* settings = SettingsManager::instance();
    settings->setCaptionMode(static_cast<CaptionMode>(m_modeCombo->currentData().toInt()));
    settings->setCaptionSize(static_cast<CaptionSize>(m_sizeCombo->currentData().toInt()));
    settings->setCaptionLinger(m_lingerSpin->value());
    settings->setCaptionColor(m_color.color);
    settings->setCaptionTranslationColor(m_translationColor.color);
    settings->setCaptionBackground(m_background.color);
    settings->setCaptionOpacity(m_opacitySlider->value());

    settings->setSpeechModel(m_speechModelCombo->currentData().toString());
    settings->setSpeechLanguage(m_speechLanguageCombo->currentData().toString());
    settings->setSpeechDetection(static_cast<SpeechDetectionMode>(m_detectionCombo->currentData().toInt()));
    settings->setSpeechUsesGpu(m_gpuCheck->isChecked());
    settings->setSpeechStreaming(m_streamingCombo->currentData().toBool());
    settings->setSpeakerColors(m_speakersCheck->isChecked());

    rememberBackend();
    for (TranslationBackend backend : BACKENDS) {
        settings->setTranslationModel(backend, m_models[backend]);
        settings->setTranslationApiKey(backend, m_keys[backend]);
    }
    settings->setTranslationBackend(m_shownBackend);
    settings->setTranslationUsesGpu(m_translationGpuCheck->isChecked());
    settings->setTranslationLanguage(m_languageCombo->currentText());

    settings->setEnableTranscriptLogging(m_logCheck->isChecked());
    settings->setTranscriptLogPath(m_logPathEdit->text().trimmed());
}

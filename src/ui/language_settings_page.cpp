#include "language_settings_page.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include "captions/whisper_models.h"

namespace {

constexpr TranslationBackend BACKENDS[] = {TranslationBackend::OpenAiApi, TranslationBackend::ClaudeApi,
                                           TranslationBackend::CodexCli, TranslationBackend::ClaudeCodeCli};

// Common languages that Whisper knows
const QStringList SPEECH_LANGUAGES = {"ar", "bg", "cs", "da", "de", "el", "en", "es", "et", "fi", "fr", "he",
                                      "hi", "hr", "hu", "id", "it", "ja", "ko", "lt", "lv", "ms", "nl", "no",
                                      "pl", "pt", "ro", "ru", "sk", "sl", "sr", "sv", "th", "tl", "tr", "uk",
                                      "vi", "zh"};

bool usesApiKey(TranslationBackend backend)
{
    return backend == TranslationBackend::OpenAiApi || backend == TranslationBackend::ClaudeApi;
}

void select(QComboBox* combo, const QVariant& data)
{
    combo->setCurrentIndex(qMax(0, combo->findData(data)));
}

QString megabytes(qint64 bytes)
{
    return QString("%1 MB").arg(qRound(bytes / 1e6));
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
    m_sizeCombo->addItem("Medium", static_cast<int>(CaptionSize::Medium));
    m_sizeCombo->addItem("Large", static_cast<int>(CaptionSize::Large));
    m_sizeCombo->addItem("Extra Large", static_cast<int>(CaptionSize::ExtraLarge));
    layout->addRow("Size:", m_sizeCombo);

    addColorChoice(layout, "Transcribed Text:", "captionColor", m_color, false);
    addColorChoice(layout, "Translated Text:", "captionTranslationColor", m_translationColor, false);
    addColorChoice(layout, "Background:", "captionBackground", m_background, true);
    return group;
}

QWidget* LanguageSettingsPage::createSpeechGroup()
{
    auto* group = new QGroupBox("Speech Recognition (Whisper, on this computer)");
    auto* layout = new QFormLayout(group);

    m_speechModelCombo = new QComboBox();
    m_speechModelCombo->setObjectName("speechModel");
    for (const WhisperModel& model : WhisperModel::all()) m_speechModelCombo->addItem(model.description, model.name);
    m_downloadButton = new QPushButton();
    m_downloadButton->setObjectName("speechModelDownload");
    auto* modelLayout = new QHBoxLayout();
    modelLayout->addWidget(m_speechModelCombo, 1);
    modelLayout->addWidget(m_downloadButton);
    layout->addRow("Model:", modelLayout);

    m_downloadProgress = new QProgressBar();
    layout->addRow("", m_downloadProgress);
    m_downloadError = new QLabel();
    m_downloadError->setObjectName("speechModelError");
    m_downloadError->setWordWrap(true);
    m_downloadError->setStyleSheet("color: #ef4444;");
    m_downloadError->hide();
    layout->addRow("", m_downloadError);

    m_speechLanguageCombo = new QComboBox();
    m_speechLanguageCombo->setObjectName("speechLanguage");
    for (const QString& code : SPEECH_LANGUAGES)
        m_speechLanguageCombo->addItem(QLocale::languageToString(QLocale(code).language()), code);
    m_speechLanguageCombo->model()->sort(0);
    m_speechLanguageCombo->insertItem(0, "Detect automatically", "auto");
    layout->addRow("Spoken Language:", m_speechLanguageCombo);

    m_gpuCheck = new QCheckBox("Use the GPU if possible");
    m_gpuCheck->setObjectName("speechUsesGpu");
    layout->addRow("", m_gpuCheck);

    auto* download = WhisperModelDownload::shared();
    connect(m_speechModelCombo, &QComboBox::currentIndexChanged, this, &LanguageSettingsPage::updateSpeechModel);
    connect(m_downloadButton, &QPushButton::clicked, this, &LanguageSettingsPage::toggleDownload);
    connect(download, &WhisperModelDownload::progress, this, [this](qint64 received) {
        m_downloadProgress->setValue(int(received / 1000));
    });
    connect(download, &WhisperModelDownload::finished, this, [this](const QString& error) {
        m_downloadError->setText(error);
        m_downloadError->setVisible(!error.isEmpty());
        updateSpeechModel();
    });
    return group;
}

QWidget* LanguageSettingsPage::createTranslationGroup()
{
    auto* group = new QGroupBox("Translation (streams and chats)");
    auto* layout = new QFormLayout(group);

    m_languageCombo = new QComboBox();
    m_languageCombo->setObjectName("translationLanguage");
    m_languageCombo->setEditable(true);
    QStringList languages;
    for (const QString& code : SPEECH_LANGUAGES) languages.append(QLocale::languageToString(QLocale(code).language()));
    languages.sort();
    m_languageCombo->addItems(languages);
    layout->addRow("Translate To:", m_languageCombo);

    m_backendCombo = new QComboBox();
    m_backendCombo->setObjectName("translationBackend");
    m_backendCombo->addItem("ChatGPT (OpenAI API)", static_cast<int>(TranslationBackend::OpenAiApi));
    m_backendCombo->addItem("Claude (Anthropic API)", static_cast<int>(TranslationBackend::ClaudeApi));
    m_backendCombo->addItem("Codex (command line)", static_cast<int>(TranslationBackend::CodexCli));
    m_backendCombo->addItem("Claude Code (command line)", static_cast<int>(TranslationBackend::ClaudeCodeCli));
    layout->addRow("Service:", m_backendCombo);

    m_modelCombo = new QComboBox();
    m_modelCombo->setObjectName("translationModel");
    m_modelCombo->setEditable(true);
    layout->addRow("Model:", m_modelCombo);

    m_keyLabel = new QLabel("API Key:");
    m_keyEdit = new QLineEdit();
    m_keyEdit->setObjectName("translationKey");
    m_keyEdit->setEchoMode(QLineEdit::Password);
    layout->addRow(m_keyLabel, m_keyEdit);

    m_backendHint = new QLabel();
    m_backendHint->setWordWrap(true);
    m_backendHint->setStyleSheet("color: gray;");
    layout->addRow("", m_backendHint);

    connect(m_backendCombo, &QComboBox::currentIndexChanged, this, [this] {
        rememberBackend();
        showBackend(static_cast<TranslationBackend>(m_backendCombo->currentData().toInt()));
    });
    return group;
}

QWidget* LanguageSettingsPage::createLogGroup()
{
    auto* group = new QGroupBox("Logging");
    auto* layout = new QVBoxLayout(group);

    m_logCheck = new QCheckBox("Save captions and translations");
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

void LanguageSettingsPage::addColorChoice(QFormLayout* layout, const QString& label, const QString& name,
                                          ColorChoice& choice, bool transparent)
{
    choice.button = new QPushButton();
    choice.button->setObjectName(name);
    choice.button->setFixedSize(60, 22);
    layout->addRow(label, choice.button);
    connect(choice.button, &QPushButton::clicked, this, [this, &choice, transparent] {
        const auto options = transparent ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions();
        const QColor color = QColorDialog::getColor(choice.color, this, "Choose Color", options);
        if (color.isValid()) setColor(choice, color);
    });
}

void LanguageSettingsPage::setColor(ColorChoice& choice, const QColor& color)
{
    choice.color = color;
    choice.button->setStyleSheet(QString("background-color: rgba(%1, %2, %3, %4); border: 1px solid #888; border-radius: 4px;")
                                     .arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha()));
}

void LanguageSettingsPage::updateSpeechModel()
{
    const WhisperModel model = WhisperModel::find(m_speechModelCombo->currentData().toString());
    const QString running = WhisperModelDownload::shared()->runningModel();

    m_downloadProgress->setVisible(!running.isEmpty());
    if (!running.isEmpty()) {
        m_downloadProgress->setMaximum(int(WhisperModel::find(running).size / 1000));
        m_downloadButton->setText("Cancel");
    } else {
        m_downloadButton->setText(model.isInstalled() ? "Installed" : "Download " + megabytes(model.size));
    }
    m_downloadButton->setEnabled(!running.isEmpty() || !model.isInstalled());
}

void LanguageSettingsPage::toggleDownload()
{
    auto* download = WhisperModelDownload::shared();
    m_downloadError->hide();
    if (download->runningModel().isEmpty()) {
        m_downloadProgress->setValue(0);
        download->start(WhisperModel::find(m_speechModelCombo->currentData().toString()));
    } else {
        download->cancel();
    }
    updateSpeechModel();
}

void LanguageSettingsPage::rememberBackend()
{
    m_models[m_shownBackend] = m_modelCombo->currentText();
    m_keys[m_shownBackend] = m_keyEdit->text();
}

void LanguageSettingsPage::showBackend(TranslationBackend backend)
{
    m_shownBackend = backend;
    m_modelCombo->clear();
    m_modelCombo->addItems(SettingsManager::suggestedTranslationModels(backend));
    m_modelCombo->setCurrentText(m_models.value(backend));
    m_keyEdit->setText(m_keys.value(backend));
    m_keyEdit->setPlaceholderText(backend == TranslationBackend::OpenAiApi ? "From $OPENAI_API_KEY if empty"
                                                                          : "From $ANTHROPIC_API_KEY if empty");
    m_keyLabel->setVisible(usesApiKey(backend));
    m_keyEdit->setVisible(usesApiKey(backend));
    m_backendHint->setText(usesApiKey(backend)
        ? "Fastest. Billed for every message and caption: smaller models cost much less and answer sooner."
        : backend == TranslationBackend::CodexCli
            ? "Runs \"codex exec\" with your Codex login. Takes some seconds longer than the API."
            : "Runs \"claude -p\" with your Claude Code login. Takes some seconds longer than the API.");
}

void LanguageSettingsPage::load()
{
    const auto* settings = SettingsManager::instance();
    select(m_modeCombo, static_cast<int>(settings->captionMode()));
    select(m_sizeCombo, static_cast<int>(settings->captionSize()));
    setColor(m_color, settings->captionColor());
    setColor(m_translationColor, settings->captionTranslationColor());
    setColor(m_background, settings->captionBackground());

    select(m_speechModelCombo, settings->speechModel());
    select(m_speechLanguageCombo, settings->speechLanguage());
    m_gpuCheck->setChecked(settings->speechUsesGpu());
    updateSpeechModel();

    m_languageCombo->setCurrentText(settings->translationLanguage());
    for (TranslationBackend backend : BACKENDS) {
        m_models[backend] = settings->translationModel(backend);
        m_keys[backend] = settings->translationApiKey(backend);
    }
    {
        const QSignalBlocker blocker(m_backendCombo);
        select(m_backendCombo, static_cast<int>(settings->translationBackend()));
    }
    showBackend(settings->translationBackend());

    m_logCheck->setChecked(settings->enableTranscriptLogging());
    m_logPathEdit->setText(settings->transcriptLogPath());
}

void LanguageSettingsPage::save()
{
    auto* settings = SettingsManager::instance();
    settings->setCaptionMode(static_cast<CaptionMode>(m_modeCombo->currentData().toInt()));
    settings->setCaptionSize(static_cast<CaptionSize>(m_sizeCombo->currentData().toInt()));
    settings->setCaptionColor(m_color.color);
    settings->setCaptionTranslationColor(m_translationColor.color);
    settings->setCaptionBackground(m_background.color);

    settings->setSpeechModel(m_speechModelCombo->currentData().toString());
    settings->setSpeechLanguage(m_speechLanguageCombo->currentData().toString());
    settings->setSpeechUsesGpu(m_gpuCheck->isChecked());

    rememberBackend();
    for (TranslationBackend backend : BACKENDS) {
        settings->setTranslationModel(backend, m_models[backend]);
        settings->setTranslationApiKey(backend, m_keys[backend]);
    }
    settings->setTranslationBackend(m_shownBackend);
    settings->setTranslationLanguage(m_languageCombo->currentText().trimmed());

    settings->setEnableTranscriptLogging(m_logCheck->isChecked());
    settings->setTranscriptLogPath(m_logPathEdit->text().trimmed());
}

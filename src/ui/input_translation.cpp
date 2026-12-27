#include "input_translation.h"
#include "chat_input.h"
#include "language_chip.h"
#include "local_models/local_model.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "state_icon.h"
#include "translation/translation_client.h"
#include <QEvent>
#include <QHBoxLayout>

InputTranslation::InputTranslation(ChatInput* input, EmoteTextEdit* edit, QVBoxLayout* layout)
    : QObject(input)
    , m_input(input)
    , m_edit(edit)
    , m_layout(layout)
    , m_button(new QPushButton(input))
{
    m_button->setObjectName("inputTranslate");
    m_button->setCheckable(true);
    m_button->setIcon(stateIcon("translate", 20));
    m_button->setIconSize(QSize(20, 20));
    m_button->setFixedSize(40, 40);
    m_button->setCursor(Qt::PointingHandCursor);
    m_button->setFocusPolicy(Qt::NoFocus);
    m_button->setStyleSheet(
        "QPushButton { background-color: transparent; border: 2px solid transparent; border-radius: 6px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-color: #3d3d3d; }"
        "QPushButton:checked { background-color: rgba(145, 71, 255, 0.25); border-color: #9147ff; }");
    m_button->installEventFilter(this);
    m_button->hide();

    auto* settings = SettingsManager::instance();
    connect(m_button, &QPushButton::clicked, this, [this, settings](bool checked) {
        settings->setTranslatesInput(m_channel.platform, m_channelName, checked);
        m_edit->setFocus();
    });
    connect(settings, &SettingsManager::inputTranslationChanged, this,
            [this](PlatformType platform, const QString& channelName) {
        if (platform != m_channel.platform || channelName.compare(m_channelName, Qt::CaseInsensitive) != 0) return;
        if (isOn() == m_view.isNull()) rebuild();
        else if (language() != m_shownLanguage) {  // To translate it again
            cancel();
            m_translator.clear();
        }
        updateButton();
        updateView();
    });
    connect(settings, &SettingsManager::settingsChanged, this, &InputTranslation::updateButton);
    connect(ModelDownload::shared(), &ModelDownload::finished, this, &InputTranslation::updateButton);
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& key) {
        if (key != m_channel || language() == m_shownLanguage) return;
        if (m_original.isEmpty()) m_translator.clear();
        updateView();
    });
    connect(m_edit->document(), &QTextDocument::contentsChange, this, &InputTranslation::onTextChange);
    connect(m_edit, &EmoteTextEdit::textEdited, this, &InputTranslation::onTextEdited);
    connect(&m_translator, &InputTranslator::changed, this, &InputTranslation::onTranslatorChanged);
}

void InputTranslation::setChannel(const ChannelKey& channel, const QString& channelName)
{
    m_channel = channel;
    m_channelName = channelName;
    m_button->show();
    updateButton();
    rebuild();
}

bool InputTranslation::isOn() const
{
    return m_channel.isValid() && SettingsManager::instance()->translatesInput(m_channel.platform, m_channelName);
}

QString InputTranslation::language() const
{
    return LanguageChip::language(m_channel, m_channelName);
}

// Nothing tells when a missing program was installed
bool InputTranslation::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Enter) updateButton();
    return QObject::eventFilter(watched, event);
}

void InputTranslation::updateButton()
{
    const QString problem = TranslationClient::problem();
    m_button->setChecked(isOn());
    m_button->setEnabled(m_edit->isEnabled() && (isOn() || problem.isEmpty()));
    m_button->setToolTip(!problem.isEmpty() ? "<qt>Can't translate: " + problem.toHtmlEscaped() + "</qt>"
                         : isOn() ? QString("Your messages are translated") : QString("Translate your messages"));
}

void InputTranslation::rebuild()
{
    if (!m_original.isEmpty()) replaceText(std::exchange(m_original, {}));
    delete m_view;
    m_translator.clear();
    if (isOn()) {
        m_view = new QWidget(m_input);
        m_view->setStyleSheet("background: transparent;");
        auto* row = new QHBoxLayout(m_view);
        row->setContentsMargins(2, 0, 2, 0);
        row->setSpacing(10);
        m_chip = new LanguageChip(m_channel, m_channelName, m_view);
        m_status = new QLabel(m_view);
        m_status->setObjectName("inputTranslation");
        m_status->setTextFormat(Qt::PlainText);
        m_status->setWordWrap(true);
        m_undo = new QPushButton("Undo", m_view);
        m_undo->setObjectName("inputTranslationUndo");
        m_undo->setFixedHeight(m_chip->height());  // The row must not grow with it
        m_undo->setCursor(Qt::PointingHandCursor);
        m_undo->setFocusPolicy(Qt::NoFocus);
        m_undo->setToolTip("Back to your text (Esc)");
        m_undo->setStyleSheet("QPushButton { background: transparent; border: none; padding: 0; color: #bf94ff; "
                              "font-size: 12px; font-weight: 600; } QPushButton:hover { color: white; }");
        connect(m_undo, &QPushButton::clicked, this, &InputTranslation::cancel);
        row->addWidget(m_chip);
        row->addWidget(m_status, 1);
        row->addWidget(m_undo);
        m_layout->insertWidget(m_layout->count() - 1, m_view);
        m_view->show();
    }
    updateView();
}

void InputTranslation::replaceText(const QString& text)
{
    m_isReplacing = true;
    m_input->setText(text);
    m_isReplacing = false;
}

// Comes before onTextEdited
void InputTranslation::onTextChange(int, int removed, int added)
{
    const int before = m_edit->document()->characterCount() - 1 - added + removed;  // Without the end of the paragraph
    m_isNewMessage = removed > 0 && removed >= before;
}

void InputTranslation::onTextEdited()
{
    if (!m_view || m_isReplacing) return;
    if (m_isNewMessage || m_edit->toMessageText().trimmed().isEmpty()) m_original.clear();
    m_translator.clear();
    updateView();
}

void InputTranslation::submit()
{
    const QString message = m_edit->toMessageText().trimmed();
    if (message.isEmpty()) return;
    const auto parts = InputTranslator::split(message, [this](const QString& word) { return m_input->isEmote(word); });
    if (!m_original.isEmpty() || isUnchanged() || parts.text.isEmpty()) emit send(message);
    else if (language().isEmpty()) m_chip->openMenu();
    else m_translator.translate(message, parts, language());
}

bool InputTranslation::isUnchanged() const
{
    return m_translator.state() == InputTranslator::State::Ready
        && m_translator.translation() == m_translator.message();
}

void InputTranslation::onTranslatorChanged()
{
    if (m_translator.state() == InputTranslator::State::Ready && !isUnchanged()) {
        m_original = m_translator.message();
        replaceText(m_translator.translation());
    }
    updateView();
}

bool InputTranslation::cancel()
{
    if (!m_original.isEmpty()) replaceText(std::exchange(m_original, {}));
    else if (m_translator.state() == InputTranslator::State::Waiting) m_translator.clear();
    else return false;
    updateView();
    return true;
}

void InputTranslation::updateView()
{
    emit sendLabelChanged(m_view && m_original.isEmpty() && !isUnchanged() ? "Translate" : "Chat");
    if (!m_view) return;
    m_shownLanguage = language();
    m_undo->setVisible(!m_original.isEmpty());

    const bool isFailed = m_translator.state() == InputTranslator::State::Failed;
    m_status->setStyleSheet(QString("color: %1; font-size: 12px; background: transparent;")
                                .arg(isFailed ? "#ff6b6b" : "#7d7d87"));
    if (!m_original.isEmpty()) m_status->setText("You wrote: " + m_original);
    else if (isUnchanged()) m_status->setText("Not translated, it seems to be in " + m_shownLanguage
                                              + ". Enter sends it");
    else if (m_shownLanguage.isEmpty()) m_status->setText("Choose the language of the chat");
    else if (isFailed) m_status->setText("Can't translate: " + m_translator.error()
                                         + ". Enter tries it again, Ctrl+Enter sends your text");
    else if (m_translator.state() == InputTranslator::State::Waiting) m_status->setText("Translating… Esc stops it");
    else m_status->setText("Enter translates, Enter again sends");
}

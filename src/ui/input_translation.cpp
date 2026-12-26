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
#include <QKeyEvent>
#include <QSettings>

namespace {

const QString TEXT_COLOR = "#efeff1";
const QString FAINT_COLOR = "#7d7d87";
const QString ERROR_COLOR = "#ff6b6b";
const QString LAYOUT_SETTING = "prototype/inputTranslationLayout";

}  // namespace

InputTranslationLayout* InputTranslationLayout::instance()
{
    static InputTranslationLayout instance;
    return &instance;
}

InputTranslationLayout::InputTranslationLayout()
{
    m_kind = static_cast<Kind>(qBound(0, QSettings().value(LAYOUT_SETTING).toInt(), COUNT - 1));
}

QString InputTranslationLayout::name(Kind kind)
{
    switch (kind) {
        case InTheBox: return "In the box";
        case CardAbove: return "Card above";
        case ReplaceText: return "Replace the text";
        case TwoFields: return "Two fields";
    }
    return {};
}

QString InputTranslationLayout::description(Kind kind)
{
    switch (kind) {
        case InTheBox: return "The box grows, the translation is under your text while you type";
        case CardAbove: return "The box stays small, the translation floats over the chat";
        case ReplaceText: return "Enter translates your text in place, Enter again sends it";
        case TwoFields: return "A second field with the translation, which you can edit";
    }
    return {};
}

void InputTranslationLayout::setKind(Kind kind)
{
    if (m_kind == kind) return;
    m_kind = kind;
    QSettings().setValue(LAYOUT_SETTING, static_cast<int>(kind));
    emit changed();
}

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
        updateButton();
        onTextEdited();
    });
    connect(settings, &SettingsManager::settingsChanged, this, &InputTranslation::updateButton);
    connect(ModelDownload::shared(), &ModelDownload::finished, this, &InputTranslation::updateButton);
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& key) {
        if (key == m_channel && language() != m_shownLanguage) onTextEdited();
    });
    connect(InputTranslationLayout::instance(), &InputTranslationLayout::changed, this, &InputTranslation::rebuild);
    connect(m_edit, &QTextEdit::textChanged, this, &InputTranslation::onTextEdited);
    connect(&m_translator, &InputTranslator::changed, this, &InputTranslation::onTranslatorChanged);
}

InputTranslation::~InputTranslation()
{
    m_translator.disconnect(this);
    delete m_view;  // The card isn't in the input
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
    m_isReplacing = true;
    if (!m_original.isEmpty()) m_input->setText(std::exchange(m_original, {}));
    m_isReplacing = false;
    m_sendsWhenReady = false;
    m_edit->setFooter(nullptr);
    delete m_view;
    m_translator.clear();
    if (isOn()) {
        switch (InputTranslationLayout::instance()->kind()) {
            case Layout::InTheBox: buildInTheBox(); break;
            case Layout::CardAbove: buildCardAbove(); break;
            case Layout::ReplaceText: buildReplaceText(); break;
            case Layout::TwoFields: buildTwoFields(); break;
        }
    }
    onTextEdited();
    updateView();
}

QLabel* InputTranslation::createLabel(QWidget* parent, int fontSize)
{
    auto* label = new QLabel(parent);
    label->setObjectName("inputTranslation");
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setProperty("fontSize", fontSize);
    return label;
}

void InputTranslation::buildInTheBox()
{
    m_view = new QWidget(m_edit);
    m_view->setStyleSheet("background: transparent;");
    auto* row = new QHBoxLayout(m_view);
    row->setContentsMargins(20, 0, 12, 8);
    row->setSpacing(10);
    m_text = createLabel(m_view, 13);
    m_chip = new LanguageChip(m_channel, m_channelName, m_view);
    row->addWidget(m_text, 1);
    row->addWidget(m_chip, 0, Qt::AlignTop);
    m_edit->setFooter(m_view);
}

void InputTranslation::buildCardAbove()
{
    // Over the chat, which is next to the input
    QWidget* chat = m_input;
    while (chat->parentWidget() && !chat->inherits("ChatWidget")) chat = chat->parentWidget();
    auto* card = new QFrame(chat);
    card->setObjectName("inputTranslationCard");
    card->setStyleSheet("#inputTranslationCard { background-color: #26262c; border: 1px solid #9147ff; "
                        "border-radius: 8px; } QLabel { background: transparent; }");
    auto* column = new QVBoxLayout(card);
    column->setContentsMargins(14, 10, 14, 10);
    column->setSpacing(8);
    m_text = createLabel(card, 15);
    column->addWidget(m_text);
    auto* row = new QHBoxLayout();
    row->setSpacing(10);
    m_chip = new LanguageChip(m_channel, m_channelName, card);
    m_hint = new QLabel("Enter sends this  ·  Ctrl+Enter sends your text", card);
    m_hint->setStyleSheet("color: " + FAINT_COLOR + "; font-size: 11px;");
    row->addWidget(m_chip);
    row->addWidget(m_hint, 1);
    column->addLayout(row);
    m_view = card;
    m_view->hide();
    chat->installEventFilter(this);
    m_input->installEventFilter(this);
}

void InputTranslation::buildReplaceText()
{
    m_view = new QWidget(m_input);
    m_view->setStyleSheet("background: transparent;");
    auto* row = new QHBoxLayout(m_view);
    row->setContentsMargins(2, 0, 2, 0);
    row->setSpacing(10);
    m_chip = new LanguageChip(m_channel, m_channelName, m_view);
    m_text = createLabel(m_view, 12);
    m_undo = new QPushButton("Undo", m_view);
    m_undo->setObjectName("inputTranslationUndo");
    m_undo->setCursor(Qt::PointingHandCursor);
    m_undo->setFocusPolicy(Qt::NoFocus);
    m_undo->setToolTip("Back to your text (Esc)");
    m_undo->setStyleSheet("QPushButton { background: transparent; border: none; color: #bf94ff; font-size: 12px; "
                          "font-weight: 600; } QPushButton:hover { color: white; }");
    connect(m_undo, &QPushButton::clicked, this, &InputTranslation::cancel);
    row->addWidget(m_chip);
    row->addWidget(m_text, 1);
    row->addWidget(m_undo);
    m_layout->insertWidget(m_layout->count() - 1, m_view);
    m_view->show();
}

void InputTranslation::buildTwoFields()
{
    m_view = new QWidget(m_input);
    m_view->setStyleSheet("background: transparent;");
    auto* row = new QHBoxLayout(m_view);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    m_second = new QLineEdit(m_view);
    m_second->setObjectName("inputTranslationField");
    m_second->setFixedHeight(40);
    m_second->installEventFilter(this);
    m_chip = new LanguageChip(m_channel, m_channelName, m_view);
    row->addWidget(m_second, 1);
    row->addWidget(m_chip);
    m_layout->addWidget(m_view);
    m_view->show();
}

void InputTranslation::onTextEdited()
{
    if (!m_view || m_isReplacing) return;
    m_sendsWhenReady = false;
    const QString message = m_edit->toMessageText().trimmed();
    if (message.isEmpty()) m_original.clear();
    // This one waits for Enter
    if (InputTranslationLayout::instance()->kind() == Layout::ReplaceText) m_translator.clear();
    else m_translator.setMessage(message, language(), [this](const QString& word) { return m_input->isEmote(word); });
    updateView();
}

void InputTranslation::submit()
{
    const QString message = m_edit->toMessageText().trimmed();
    if (message.isEmpty()) return;
    if (language().isEmpty()) return m_chip->openMenu();
    const bool isReplacing = InputTranslationLayout::instance()->kind() == Layout::ReplaceText;
    if (isReplacing && !m_original.isEmpty()) {
        emit send(message);
        return;
    }
    m_translator.setMessage(message, language(), [this](const QString& word) { return m_input->isEmote(word); });
    const bool isReady = m_translator.state() == InputTranslator::State::Ready;
    if (isReady && m_second && !m_second->text().trimmed().isEmpty()) {
        emit send(m_second->text().trimmed());  // It may have been changed there
        return;
    }
    m_sendsWhenReady = true;
    if (isReady) return onTranslatorChanged();
    m_translator.translateNow();
    updateView();
}

void InputTranslation::onTranslatorChanged()
{
    if (!m_view) return;
    const bool isReady = m_translator.state() == InputTranslator::State::Ready;
    if (m_translator.state() == InputTranslator::State::Failed) m_sendsWhenReady = false;
    if (isReady && m_second) m_second->setText(m_translator.translation());
    if (isReady && m_sendsWhenReady) {
        m_sendsWhenReady = false;
        const QString translation = m_second ? m_second->text().trimmed() : m_translator.translation();
        const bool isReplacing = InputTranslationLayout::instance()->kind() == Layout::ReplaceText;
        if (!isReplacing || translation == m_translator.message()) {
            emit send(translation);
            return;
        }
        m_isReplacing = true;
        m_original = m_translator.message();
        m_input->setText(translation);
        m_isReplacing = false;
    }
    updateView();
}

bool InputTranslation::cancel()
{
    if (!m_view) return false;
    if (m_sendsWhenReady) {
        m_sendsWhenReady = false;
        if (InputTranslationLayout::instance()->kind() == Layout::ReplaceText) m_translator.clear();
    } else if (!m_original.isEmpty()) {
        m_input->setText(std::exchange(m_original, {}));
    } else {
        return false;
    }
    updateView();
    return true;
}

void InputTranslation::clear()
{
    m_sendsWhenReady = false;
    m_original.clear();
    m_translator.clear();
    if (m_second) m_second->clear();
}

QString InputTranslation::statusText(QString* color) const
{
    *color = FAINT_COLOR;
    if (language().isEmpty()) return "Choose the language of the chat";
    switch (m_translator.state()) {
        case InputTranslator::State::Empty: return QString("Your message in %1").arg(language());
        case InputTranslator::State::Waiting:
            if (m_sendsWhenReady) return "Translating… sent as soon as it is ready, Esc stops it";
            return m_translator.translation().isEmpty() ? QString("Translating…") : m_translator.translation();
        case InputTranslator::State::Failed:
            *color = ERROR_COLOR;
            return "Can't translate: " + m_translator.error() + ". Enter tries it again, Ctrl+Enter sends your text";
        case InputTranslator::State::Ready:
            *color = TEXT_COLOR;
            return m_translator.translation();
    }
    return {};
}

void InputTranslation::updateView()
{
    if (!m_view) {
        emit sendLabelChanged("Chat");
        return;
    }
    m_shownLanguage = language();
    QString color;
    QString text = statusText(&color);
    const bool isReplacing = InputTranslationLayout::instance()->kind() == Layout::ReplaceText;
    if (isReplacing && m_translator.state() != InputTranslator::State::Failed && !language().isEmpty()) {
        color = FAINT_COLOR;
        text = !m_original.isEmpty() ? "You wrote: " + m_original
               : m_sendsWhenReady ? QString("Translating…") : QString("Enter translates, Enter again sends");
    }
    emit sendLabelChanged(isReplacing && m_original.isEmpty() ? "Translate" : "Chat");
    if (m_undo) m_undo->setVisible(!m_original.isEmpty());
    if (m_text) {
        m_text->setText(text);
        m_text->setStyleSheet(QString("color: %1; font-size: %2px; background: transparent;")
                                  .arg(color).arg(m_text->property("fontSize").toInt()));
    }
    if (m_second) {
        // The last translation stays while a new one is on its way
        const bool isStale = m_translator.state() != InputTranslator::State::Ready;
        if (m_translator.state() == InputTranslator::State::Empty || m_translator.state() == InputTranslator::State::Failed
            || m_sendsWhenReady) m_second->clear();
        m_second->setPlaceholderText(text);
        m_second->setStyleSheet(QString(
            "QLineEdit { background-color: #18181b; border: 2px solid #3d3d3d; border-radius: 6px; padding: 4px 16px; "
            "color: %1; font-size: 14px; } QLineEdit:focus { border-color: #9147ff; }")
                .arg(m_translator.state() == InputTranslator::State::Failed ? ERROR_COLOR
                     : isStale ? FAINT_COLOR : TEXT_COLOR));
    }
    if (InputTranslationLayout::instance()->kind() == Layout::InTheBox) m_edit->updateFooter();
    if (InputTranslationLayout::instance()->kind() == Layout::CardAbove) placeCard();
}

void InputTranslation::placeCard()
{
    const bool isShown = m_edit->isEnabled() && !m_edit->toMessageText().trimmed().isEmpty();
    m_view->setVisible(isShown);
    if (!isShown) return;
    const QPoint input = m_input->mapTo(m_view->parentWidget(), QPoint(0, 0));
    const int height = m_view->layout()->totalHeightForWidth(m_input->width());
    m_view->setGeometry(input.x(), qMax(0, input.y() - height - 20), m_input->width(), height);
    m_view->raise();
}

bool InputTranslation::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_second && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        const QString text = m_second->text().trimmed();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            if (m_translator.state() == InputTranslator::State::Ready && !text.isEmpty()) emit send(text);
            else submit();
            return true;
        }
        if (key == Qt::Key_Escape && cancel()) return true;
    }
    if ((event->type() == QEvent::Resize || event->type() == QEvent::Move) && m_view
        && InputTranslationLayout::instance()->kind() == Layout::CardAbove) placeCard();
    return QObject::eventFilter(watched, event);
}

#include "chat_input.h"
#include "emote_picker.h"
#include "input_translation.h"
#include "emotes/emote_cache.h"
#include "services/image_cache.h"
#include "database/emote_usage_dao.h"
#include <QLabel>
#include <QVBoxLayout>
#include <QRegularExpression>
#include <QIcon>
#include <QPainter>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QScrollBar>
#include <QAbstractTextDocumentLayout>
#include <algorithm>

static constexpr int EMOTE_DISPLAY_HEIGHT = 22;
static constexpr int INPUT_HEIGHT = 40;
static constexpr int TOGGLE_SPACE = 28;

// --- EmoteObjectInterface ---
// Custom text object that reports font-matching metrics to the layout engine
// so the cursor doesn't jump when moving between text and emote positions.

QSizeF EmoteObjectInterface::intrinsicSize(QTextDocument* doc, int posInDocument,
                                           const QTextFormat& format)
{
    Q_UNUSED(posInDocument);

    QFontMetrics fm(doc->defaultFont());
    // Qt treats the full intrinsic height as ASCENT (above baseline), with descent=0.
    // Text has ascent = fm.ascent().  If we return fm.height(), the line ascent gets
    // bumped above the text ascent, shifting the baseline down on lines with emotes.
    // Return fm.ascent() so the object's ascent contribution matches text exactly.
    int h = fm.ascent();

    // Calculate width from the stored pixmap's aspect ratio at display size
    QString urlStr = format.property(EmoteUrl).toString();
    if (!urlStr.isEmpty()) {
        QUrl url(urlStr);
        QVariant res = doc->resource(QTextDocument::ImageResource, url);
        if (res.canConvert<QPixmap>()) {
            QPixmap pm = res.value<QPixmap>();
            if (!pm.isNull() && pm.height() > 0) {
                double scale = static_cast<double>(EMOTE_DISPLAY_HEIGHT) / pm.height();
                return QSizeF(pm.width() * scale, h);
            }
        }
    }

    return QSizeF(h, h);
}

void EmoteObjectInterface::drawObject(QPainter* painter, const QRectF& rect,
                                      QTextDocument* doc, int posInDocument,
                                      const QTextFormat& format)
{
    Q_UNUSED(posInDocument);

    QString urlStr = format.property(EmoteUrl).toString();
    if (urlStr.isEmpty()) return;

    QUrl url(urlStr);
    QVariant res = doc->resource(QTextDocument::ImageResource, url);
    if (!res.canConvert<QPixmap>()) return;

    QPixmap pm = res.value<QPixmap>();
    if (pm.isNull()) return;

    // Scale to display height
    QPixmap scaled = pm.scaledToHeight(EMOTE_DISPLAY_HEIGHT, Qt::SmoothTransformation);

    // rect height = fm.ascent() (the ascent area above baseline).
    // Center emote vertically within the ascent area so it looks natural alongside text.
    double y = rect.top() + (rect.height() - scaled.height()) / 2.0;
    painter->drawPixmap(QPointF(rect.left(), y), scaled);
}

// --- EmoteTextEdit ---

EmoteTextEdit::EmoteTextEdit(QWidget* parent)
    : QTextEdit(parent)
    , m_toggleButton(new QPushButton(this))
{
    // Single-line behavior
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setLineWrapMode(QTextEdit::NoWrap);
    setTabChangesFocus(false);
    setAcceptRichText(false);
    setFixedHeight(INPUT_HEIGHT);
    document()->setDocumentMargin(4);
    setViewportMargins(0, 0, TOGGLE_SPACE, 0);

    // Register custom emote object handler
    auto* handler = new EmoteObjectInterface(this);
    document()->documentLayout()->registerHandler(EmoteObjectType, handler);

    // Toggle button (Chrome URL-bar style)
    m_toggleButton->setFixedSize(24, 24);
    m_toggleButton->setCursor(Qt::PointingHandCursor);
    m_toggleButton->setToolTip("Toggle emote images");
    m_toggleButton->setStyleSheet(R"(
        QPushButton {
            background-color: transparent;
            border: none;
            border-radius: 4px;
            padding: 2px;
        }
        QPushButton:hover {
            background-color: rgba(255, 255, 255, 0.1);
        }
        QPushButton:pressed {
            background-color: rgba(145, 71, 255, 0.2);
        }
    )");
    updateToggleIcon();
    positionToggleButton();

    connect(m_toggleButton, &QPushButton::clicked, this, [this]() {
        setRichMode(!m_richMode);
    });

    connect(document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!m_suppressTextEdited) {
            emit textEdited();
        }
    });
}

void EmoteTextEdit::setGhostText(const QString& text)
{
    if (m_ghostText != text) {
        m_ghostText = text;
        viewport()->update();
    }
}

void EmoteTextEdit::clearGhostText()
{
    if (!m_ghostText.isEmpty()) {
        m_ghostText.clear();
        viewport()->update();
    }
}

void EmoteTextEdit::setRichMode(bool enabled)
{
    if (m_richMode == enabled) return;
    m_richMode = enabled;
    updateToggleIcon();
    emit richModeChanged(enabled);
}

void EmoteTextEdit::insertEmoteImage(const Emote& emote, const QPixmap& pixmap)
{
    // Store the full-res pixmap as a document resource
    QUrl resourceUrl(QString("emote://%1").arg(emote.code()));
    document()->addResource(QTextDocument::ImageResource, resourceUrl, pixmap);

    // Insert a custom object (not a regular image) so EmoteObjectInterface controls metrics
    QTextCharFormat charFmt;
    charFmt.setObjectType(EmoteObjectType);
    charFmt.setProperty(EmoteCode, emote.code());
    charFmt.setProperty(EmoteUrl, resourceUrl.toString());
    charFmt.setToolTip(emote.code());

    QTextCursor cursor = textCursor();
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), charFmt);
    setTextCursor(cursor);
}

void EmoteTextEdit::replaceEmoteImagesWithText()
{
    QString plainText = toMessageText();
    m_suppressTextEdited = true;
    clear();
    QTextCursor cursor = textCursor();
    cursor.insertText(plainText);
    setTextCursor(cursor);
    m_suppressTextEdited = false;
}

void EmoteTextEdit::replaceEmoteTextWithImages(const QString& channelId, int accountId)
{
    QString text = toPlainText();
    QStringList words = text.split(' ');

    m_suppressTextEdited = true;
    clear();
    QTextCursor cursor = textCursor();

    for (int i = 0; i < words.size(); ++i) {
        if (i > 0) cursor.insertText(" ");

        const QString& word = words[i];
        if (word.isEmpty()) continue;

        Emote emote = EmoteCache::instance()->findEmote(word, channelId, accountId);
        if (emote.isValid()) {
            QUrl url = emote.bestUrl(EMOTE_DISPLAY_HEIGHT);
            QPixmap pixmap = ImageCache::instance()->getImage(url);

            if (pixmap.isNull() && emote.isAnimated()) {
                QMovie* movie = ImageCache::instance()->getAnimation(url);
                if (movie && movie->isValid()) {
                    QImage frame = movie->currentImage();
                    if (!frame.isNull()) pixmap = QPixmap::fromImage(frame);
                }
            }

            if (!pixmap.isNull()) {
                QUrl resourceUrl(QString("emote://%1").arg(emote.code()));
                document()->addResource(QTextDocument::ImageResource, resourceUrl, pixmap);

                QTextCharFormat charFmt;
                charFmt.setObjectType(EmoteObjectType);
                charFmt.setProperty(EmoteCode, emote.code());
                charFmt.setProperty(EmoteUrl, resourceUrl.toString());
                charFmt.setToolTip(emote.code());
                cursor.insertText(QString(QChar::ObjectReplacementCharacter), charFmt);
                continue;
            }
        }
        cursor.insertText(word);
    }

    setTextCursor(cursor);
    m_suppressTextEdited = false;
}

QString EmoteTextEdit::toMessageText() const
{
    QString result;
    QTextBlock block = document()->begin();

    while (block.isValid()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            QTextFragment fragment = it.fragment();
            if (!fragment.isValid()) continue;

            QTextCharFormat fmt = fragment.charFormat();
            if (fmt.objectType() == EmoteObjectType) {
                QString emoteCode = fmt.property(EmoteCode).toString();
                if (!emoteCode.isEmpty()) {
                    result += emoteCode;
                }
            } else if (fmt.isImageFormat()) {
                // Legacy image format fallback
                QTextImageFormat imgFmt = fmt.toImageFormat();
                QString emoteCode = imgFmt.toolTip();
                if (!emoteCode.isEmpty()) {
                    result += emoteCode;
                }
            } else {
                result += fragment.text();
            }
        }
        block = block.next();
    }

    return result;
}

int EmoteTextEdit::cursorPosition() const
{
    return textCursor().position();
}

int EmoteTextEdit::emoteDisplayHeight() const
{
    return EMOTE_DISPLAY_HEIGHT;
}

void EmoteTextEdit::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        emit returnPressed();
        return;
    }
    QTextEdit::keyPressEvent(event);
}

void EmoteTextEdit::paintEvent(QPaintEvent* event)
{
    QTextEdit::paintEvent(event);

    if (m_ghostText.isEmpty()) return;

    QPainter painter(viewport());
    QRect cr = cursorRect();

    painter.setFont(font());
    painter.setPen(QColor(99, 99, 102));  // #636366 dimmed

    QFontMetrics fm(font());
    int x = cr.right() + 1;
    int baseline = cr.bottom() - fm.descent();
    int availableWidth = viewport()->width() - x - 32;

    if (availableWidth > 0) {
        painter.drawText(x, baseline, m_ghostText);
    }
}

void EmoteTextEdit::resizeEvent(QResizeEvent* event)
{
    QTextEdit::resizeEvent(event);
    positionToggleButton();
    if (event->size().width() != event->oldSize().width()) updateFooter();
    else placeFooter();
}

void EmoteTextEdit::setFooter(QWidget* footer)
{
    m_footer = footer;
    if (footer) footer->show();
    updateFooter();
}

void EmoteTextEdit::updateFooter()
{
    const int height = m_footer ? m_footer->layout()->totalHeightForWidth(width()) : 0;
    setViewportMargins(0, 0, TOGGLE_SPACE, height);
    setFixedHeight(INPUT_HEIGHT + height);
    placeFooter();
}

void EmoteTextEdit::placeFooter()
{
    if (m_footer) m_footer->setGeometry(0, INPUT_HEIGHT, width(), height() - INPUT_HEIGHT);
}

bool EmoteTextEdit::canInsertFromMimeData(const QMimeData* source) const
{
    // Dragged tabs, panes and streams carry their name as text, but belong to the split view
    for (const auto& format : source->formats())
        if (format.startsWith("application/x-streamchat-")) return false;
    return source->hasText();
}

void EmoteTextEdit::insertFromMimeData(const QMimeData* source)
{
    if (source->hasText()) {
        QString text = source->text();
        text.replace('\n', ' ');
        text.replace('\r', ' ');
        insertPlainText(text);
    }
}

void EmoteTextEdit::positionToggleButton()
{
    int btnSize = 24;
    int x = width() - btnSize - 6;
    int y = (INPUT_HEIGHT - btnSize) / 2;
    m_toggleButton->setGeometry(x, y, btnSize, btnSize);
}

void EmoteTextEdit::updateToggleIcon()
{
    QIcon icon(":/icons/image.svg");
    m_toggleButton->setIcon(icon);
    m_toggleButton->setIconSize(QSize(18, 18));

    if (m_richMode) {
        m_toggleButton->setStyleSheet(R"(
            QPushButton {
                background-color: transparent;
                border: none;
                border-radius: 4px;
                padding: 2px;
            }
            QPushButton:hover {
                background-color: rgba(255, 255, 255, 0.1);
            }
            QPushButton:pressed {
                background-color: rgba(145, 71, 255, 0.2);
            }
        )");
    } else {
        m_toggleButton->setStyleSheet(R"(
            QPushButton {
                background-color: transparent;
                border: none;
                border-radius: 4px;
                padding: 2px;
            }
            QPushButton:hover {
                background-color: rgba(255, 255, 255, 0.1);
            }
            QPushButton:pressed {
                background-color: rgba(145, 71, 255, 0.2);
            }
        )");
        QPixmap px = icon.pixmap(18, 18);
        QPixmap dimmed(px.size());
        dimmed.fill(Qt::transparent);
        QPainter p(&dimmed);
        p.setOpacity(0.35);
        p.drawPixmap(0, 0, px);
        p.end();
        m_toggleButton->setIcon(QIcon(dimmed));
    }
}

// --- ChatInput ---

ChatInput::ChatInput(QWidget* parent)
    : QWidget(parent)
    , m_layout(new QHBoxLayout())
    , m_input(new EmoteTextEdit(this))
    , m_emoteButton(new QPushButton(this))
    , m_sendButton(new QPushButton("Chat", this))
    , m_replyWidget(new QWidget(this))
    , m_replyLabel(new QLabel(this))
    , m_cancelReplyButton(new QPushButton(QString::fromUtf8("\xC3\x97"), this))
    , m_emotePicker(new EmotePicker(this))
{
    m_input->setObjectName("chatMessageInput");
    // Main layout
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);

    // Reply widget (hidden by default)
    QHBoxLayout* replyLayout = new QHBoxLayout(m_replyWidget);
    replyLayout->setContentsMargins(8, 8, 8, 0);
    m_replyWidget->setStyleSheet(
        "background-color: rgba(145, 71, 255, 0.1); "
        "border-radius: 6px; "
        "border-left: 3px solid #9147ff;"
    );
    m_replyLabel->setStyleSheet(
        "color: #bf94ff; "
        "font-size: 12px; "
        "font-weight: 500; "
        "background: transparent;"
    );
    m_cancelReplyButton->setFixedSize(24, 24);
    m_cancelReplyButton->setStyleSheet(
        "QPushButton { "
        "   border: none; "
        "   color: #adadb8; "
        "   font-size: 16px; "
        "   font-weight: bold; "
        "   background: transparent; "
        "   border-radius: 12px; "
        "} "
        "QPushButton:hover { "
        "   color: #efeff1; "
        "   background-color: rgba(255, 255, 255, 0.1); "
        "}"
    );
    replyLayout->addWidget(m_replyLabel);
    replyLayout->addStretch();
    replyLayout->addWidget(m_cancelReplyButton);
    m_replyWidget->setLayout(replyLayout);
    m_replyWidget->hide();

    connect(m_cancelReplyButton, &QPushButton::clicked, this, &ChatInput::clearReply);

    mainLayout->addWidget(m_replyWidget);

    // Input row
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(8);

    // Modern text input styling
    m_input->setPlaceholderText("Send a message");
    m_input->setStyleSheet(
        "QTextEdit { "
        "   background-color: #18181b; "
        "   border: 2px solid #3d3d3d; "
        "   border-radius: 6px; "
        "   padding: 4px 14px; "
        "   color: #efeff1; "
        "   font-size: 14px; "
        "   selection-background-color: #9147ff; "
        "} "
        "QTextEdit:focus { "
        "   border-color: #9147ff; "
        "} "
        "QTextEdit:hover:!focus { "
        "   border-color: #53535f; "
        "} "
        "QTextEdit:disabled { "
        "   background-color: #0e0e10; "
        "   border-color: #26262c; "
        "   color: #53535f; "
        "}"
    );

    // Modern send button
    m_sendButton->setMinimumHeight(40);
    m_sendButton->setMinimumWidth(70);
    m_sendButton->setStyleSheet(
        "QPushButton { "
        "   background-color: #9147ff; "
        "   color: white; "
        "   border: none; "
        "   border-radius: 6px; "
        "   padding: 8px 16px; "
        "   font-weight: 600; "
        "   font-size: 13px; "
        "} "
        "QPushButton:hover { "
        "   background-color: #772ce8; "
        "} "
        "QPushButton:pressed { "
        "   background-color: #5c16c5; "
        "} "
        "QPushButton:disabled { "
        "   background-color: #3d3d3d; "
        "   color: #636366; "
        "}"
    );

    // Emote picker button
    m_emoteButton->setIcon(QIcon(":/icons/smile.svg"));
    m_emoteButton->setIconSize(QSize(24, 24));
    m_emoteButton->setFixedSize(40, 40);
    m_emoteButton->setCursor(Qt::PointingHandCursor);
    m_emoteButton->setToolTip("Emotes");
    m_emoteButton->setStyleSheet(R"(
        QPushButton {
            background-color: transparent;
            border: 2px solid transparent;
            border-radius: 6px;
        }
        QPushButton:hover {
            background-color: rgba(255, 255, 255, 0.1);
            border-color: #3d3d3d;
        }
        QPushButton:pressed {
            background-color: rgba(145, 71, 255, 0.2);
            border-color: #9147ff;
        }
        QPushButton:disabled {
            opacity: 0.5;
        }
    )");

    m_translation = new InputTranslation(this, m_input, mainLayout);
    m_layout->addWidget(m_input, 1);
    m_layout->addWidget(m_translation->button(), 0, Qt::AlignTop);
    m_layout->addWidget(m_emoteButton, 0, Qt::AlignTop);
    m_layout->addWidget(m_sendButton, 0, Qt::AlignTop);

    QWidget* inputRow = new QWidget(this);
    inputRow->setObjectName("chatInputRow");
    inputRow->setStyleSheet("#chatInputRow { background: transparent; }");
    inputRow->setLayout(m_layout);
    mainLayout->addWidget(inputRow);

    setLayout(mainLayout);

    // Connections
    connect(m_sendButton, &QPushButton::clicked, this, &ChatInput::onSendClicked);
    connect(m_input, &EmoteTextEdit::returnPressed, this, &ChatInput::onReturnPressed);
    connect(m_emoteButton, &QPushButton::clicked, this, &ChatInput::onEmoteButtonClicked);
    connect(m_emotePicker, &EmotePicker::emoteSelected, this, &ChatInput::onEmoteSelected);
    connect(m_emotePicker, &EmotePicker::emoteDoubleClicked, this, [this](const QString& code) {
        onEmoteSelected(code);
        m_input->setFocus();
    });

    connect(m_translation, &InputTranslation::send, this, &ChatInput::send);
    connect(m_translation, &InputTranslation::sendLabelChanged, m_sendButton, &QPushButton::setText);

    // Emote autocomplete
    connect(m_input, &EmoteTextEdit::textEdited, this, &ChatInput::updateCompletions);
    m_input->installEventFilter(this);

    // Rich mode toggle: convert existing content
    connect(m_input, &EmoteTextEdit::richModeChanged, this, [this](bool enabled) {
        if (enabled) {
            m_input->replaceEmoteTextWithImages(m_channelId, m_accountId);
        } else {
            m_input->replaceEmoteImagesWithText();
        }
    });
}

void ChatInput::setEnabled(bool enabled)
{
    m_input->setEnabled(enabled);
    m_emoteButton->setEnabled(enabled);
    m_sendButton->setEnabled(enabled);
    m_translation->updateButton();

    if (!enabled) {
        m_input->setPlaceholderText("Connect to chat to send messages");
        clearCompletionState();
    } else {
        m_input->setPlaceholderText("Send a message");
    }
}

void ChatInput::setAnonymous(bool anonymous)
{
    m_input->setEnabled(!anonymous);
    m_emoteButton->setEnabled(!anonymous);
    m_sendButton->setEnabled(!anonymous);
    m_translation->updateButton();

    if (anonymous) {
        m_input->setPlaceholderText("Anonymous connection - log in to chat");
        clearCompletionState();
    } else {
        m_input->setPlaceholderText("Send a message");
    }
}

void ChatInput::setChannelId(const QString& channelId)
{
    m_channelId = channelId;
    m_emotePicker->setChannelId(channelId);
    clearCompletionState();
}

void ChatInput::setAccountId(int accountId)
{
    m_accountId = accountId;
    m_emotePicker->setAccountId(accountId);
}

void ChatInput::setPlatform(PlatformType platform)
{
    m_emotePicker->setPlatform(platform);
}

void ChatInput::setChannel(const ChannelKey& channel, const QString& channelName)
{
    m_translation->setChannel(channel, channelName);
}

void ChatInput::setReplyTo(const QString& messageId, const QString& username)
{
    m_replyToId = messageId;
    m_replyToUsername = username;
    m_replyLabel->setText(QString("Replying to @%1").arg(username));
    m_replyWidget->show();
    m_input->setFocus();
}

void ChatInput::clearReply()
{
    m_replyToId.clear();
    m_replyToUsername.clear();
    m_replyWidget->hide();
    emit replyCancelled();
}

void ChatInput::insertMention(const QString& username)
{
    QTextCursor cursor = m_input->textCursor();
    const int start = cursor.selectionStart();
    const bool needsSpace = start > 0 && !m_input->document()->characterAt(start - 1).isSpace();
    cursor.insertText((needsSpace ? " @" : "@") + username + " ");
    m_input->setTextCursor(cursor);
    m_input->setFocus();
}

QString ChatInput::text() const
{
    return m_input->toMessageText();
}

void ChatInput::setText(const QString& text)
{
    m_suppressUpdate = true;
    m_input->setPlainText(text);
    if (m_input->richMode()) m_input->replaceEmoteTextWithImages(m_channelId, m_accountId);
    m_input->moveCursor(QTextCursor::End);
    m_suppressUpdate = false;
    clearCompletionState();
}

bool ChatInput::isEmote(const QString& word) const
{
    return EmoteCache::instance()->findEmote(word, m_channelId, m_accountId).isValid();
}

void ChatInput::clear()
{
    m_translation->clear();
    m_input->clear();
    clearReply();
    clearCompletionState();
}

void ChatInput::setFocus()
{
    m_input->setFocus();
}

void ChatInput::onSendClicked()
{
    QString message = m_input->toMessageText().trimmed();
    if (message.isEmpty()) {
        return;
    }
    if (m_translation->isOn()) m_translation->submit();
    else send(message);
}

void ChatInput::send(const QString& message)
{
    trackEmoteUsage(message);

    if (!m_replyToId.isEmpty()) {
        emit replySubmitted(message, m_replyToId);
    } else {
        emit messageSubmitted(message);
    }

    clear();
}

void ChatInput::trackEmoteUsage(const QString& message)
{
    if (m_channelId.isEmpty() || m_accountId == 0) return;

    static EmoteUsageDao* usageDao = new EmoteUsageDao(nullptr);

    QStringList words = message.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);

    for (const QString& word : words) {
        Emote emote = EmoteCache::instance()->findEmote(word, m_channelId, m_accountId);
        if (emote.isValid()) {
            usageDao->recordUsage(emote.code(), emote.id(), emote.provider(), m_channelId, m_accountId);
        }
    }
}

void ChatInput::onReturnPressed()
{
    onSendClicked();
}

void ChatInput::onEmoteButtonClicked()
{
    if (m_emotePicker->isVisible()) {
        m_emotePicker->hide();
        return;
    }

    QPoint buttonPos = m_emoteButton->mapToGlobal(QPoint(0, 0));
    int pickerX = buttonPos.x() - m_emotePicker->width() + m_emoteButton->width();
    int pickerY = buttonPos.y() - m_emotePicker->height() - 8;

    if (pickerX < 0) pickerX = 0;
    if (pickerY < 0) {
        pickerY = buttonPos.y() + m_emoteButton->height() + 8;
    }

    m_emotePicker->move(pickerX, pickerY);
    m_emotePicker->show();
}

void ChatInput::onEmoteSelected(const QString& emoteCode)
{
    Emote emote = EmoteCache::instance()->findEmote(emoteCode, m_channelId, m_accountId);

    // Add space before if needed
    QTextCursor cursor = m_input->textCursor();
    if (cursor.position() > 0) {
        cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, 1);
        QString charBefore = cursor.selectedText();
        cursor.clearSelection();
        cursor.movePosition(QTextCursor::Right);
        m_input->setTextCursor(cursor);
        if (!charBefore.isEmpty() && charBefore != " " &&
            charBefore[0] != QChar::ObjectReplacementCharacter) {
            m_input->insertPlainText(" ");
        }
    }

    if (emote.isValid()) {
        insertEmoteAtCursor(emote);
    } else {
        m_input->insertPlainText(emoteCode);
    }
    m_input->insertPlainText(" ");
    m_input->setFocus();
}

void ChatInput::insertEmoteAtCursor(const Emote& emote)
{
    if (!m_input->richMode()) {
        m_input->insertPlainText(emote.code());
        return;
    }

    QUrl url = emote.bestUrl(EMOTE_DISPLAY_HEIGHT);
    QPixmap pixmap = ImageCache::instance()->getImage(url);

    if (pixmap.isNull() && emote.isAnimated()) {
        QMovie* movie = ImageCache::instance()->getAnimation(url);
        if (movie && movie->isValid()) {
            QImage frame = movie->currentImage();
            if (!frame.isNull()) {
                pixmap = QPixmap::fromImage(frame);
            }
        }
    }

    if (pixmap.isNull()) {
        m_input->insertPlainText(emote.code());
        return;
    }

    m_input->insertEmoteImage(emote, pixmap);
}

// --- Emote autocomplete ---

QString ChatInput::currentWord(int* outWordStart) const
{
    QTextCursor cursor = m_input->textCursor();
    int pos = cursor.position();
    QString blockText = cursor.block().text();
    int blockPos = pos - cursor.block().position();

    int start = blockPos;
    while (start > 0 && blockText[start - 1] != ' ' &&
           blockText[start - 1] != QChar::ObjectReplacementCharacter) {
        start--;
    }

    if (outWordStart) {
        *outWordStart = cursor.block().position() + start;
    }

    return blockText.mid(start, blockPos - start);
}

void ChatInput::clearCompletionState()
{
    m_input->clearGhostText();
    m_completionMatches.clear();
    m_completionIndex = -1;
    m_completionPrefix.clear();
    m_completionWordStart = -1;
    m_tabCycling = false;
}

void ChatInput::updateCompletions()
{
    if (m_suppressUpdate) return;

    m_tabCycling = false;

    int wordStart = -1;
    QString word = currentWord(&wordStart);

    if (word.length() < 2) {
        clearCompletionState();
        return;
    }

    m_completionPrefix = word;
    m_completionWordStart = wordStart;

    QList<Emote> allResults = EmoteCache::instance()->searchEmotes(word, m_channelId, 50, m_accountId);

    // Filter to case-sensitive prefix matches only
    QList<Emote> results;
    for (const Emote& e : allResults) {
        if (e.code().startsWith(word)) {
            results.append(e);
            if (results.size() >= 20) break;
        }
    }

    // Sort by code length (shorter = more relevant)
    std::stable_sort(results.begin(), results.end(),
        [](const Emote& a, const Emote& b) {
            return a.code().length() < b.code().length();
        });

    m_completionMatches = results;
    m_completionIndex = 0;

    if (!results.isEmpty()) {
        QString suffix = results.first().code().mid(word.length());
        m_input->setGhostText(suffix);
    } else {
        m_input->clearGhostText();
    }
}

void ChatInput::acceptCompletion()
{
    if (m_completionMatches.isEmpty()) return;

    int index = m_tabCycling ? m_completionIndex : 0;
    if (index < 0 || index >= m_completionMatches.size()) {
        index = 0;
    }

    const Emote& emote = m_completionMatches[index];

    m_suppressUpdate = true;

    QTextCursor cursor = m_input->textCursor();
    int curPos = cursor.position();

    cursor.setPosition(m_completionWordStart);
    cursor.setPosition(curPos, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    m_input->setTextCursor(cursor);

    insertEmoteAtCursor(emote);
    m_input->insertPlainText(" ");

    m_input->clearGhostText();

    m_tabCycling = true;
    m_completionIndex = (index + 1) % m_completionMatches.size();

    m_suppressUpdate = false;
}

bool ChatInput::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == m_input && event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);

        // Backspace: convert emote image back to text code
        // If char before cursor is space and char before that is an emote, remove
        // the space AND convert the emote in one action.
        // If char before cursor is the emote directly, just convert it.
        if (keyEvent->key() == Qt::Key_Backspace && m_input->richMode()) {
            QTextCursor cursor = m_input->textCursor();
            if (!cursor.hasSelection() && cursor.position() > 0) {
                int pos = cursor.position();
                QString blockText = cursor.block().text();
                int blockPos = pos - cursor.block().position();

                int emotePos = -1;  // position of the ObjectReplacementCharacter to convert

                if (blockPos >= 1 && blockText[blockPos - 1] == QChar::ObjectReplacementCharacter) {
                    // Directly behind an emote
                    emotePos = pos - 1;
                } else if (blockPos >= 2 && blockText[blockPos - 1] == ' '
                           && blockText[blockPos - 2] == QChar::ObjectReplacementCharacter) {
                    // Behind "emote + space" — remove both
                    emotePos = pos - 2;
                }

                if (emotePos >= 0) {
                    // Read the emote code from the format at emotePos
                    cursor.setPosition(emotePos);
                    cursor.setPosition(emotePos + 1, QTextCursor::KeepAnchor);
                    QTextCharFormat fmt = cursor.charFormat();
                    QString emoteCode = fmt.property(EmoteCode).toString();

                    if (!emoteCode.isEmpty()) {
                        m_suppressUpdate = true;
                        // Select from emote through current position (includes trailing space if any)
                        cursor.setPosition(emotePos);
                        cursor.setPosition(pos, QTextCursor::KeepAnchor);
                        cursor.removeSelectedText();
                        cursor.insertText(emoteCode);
                        m_input->setTextCursor(cursor);
                        m_suppressUpdate = false;
                        return true;
                    }

                    // Reset cursor if we didn't handle it
                    cursor.clearSelection();
                    cursor.setPosition(pos);
                    m_input->setTextCursor(cursor);
                }
            }
        }

        // Space: auto-replace recognized emote codes with images (rich mode only)
        if (keyEvent->key() == Qt::Key_Space && m_input->richMode()) {
            int wordStart = -1;
            QString word = currentWord(&wordStart);

            if (!word.isEmpty()) {
                Emote emote = EmoteCache::instance()->findEmote(word, m_channelId, m_accountId);
                if (emote.isValid()) {
                    m_suppressUpdate = true;

                    QTextCursor cursor = m_input->textCursor();
                    cursor.setPosition(wordStart);
                    cursor.setPosition(wordStart + word.length(), QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                    m_input->setTextCursor(cursor);

                    insertEmoteAtCursor(emote);
                    m_input->insertPlainText(" ");

                    clearCompletionState();
                    m_suppressUpdate = false;
                    return true;
                }
            }
        }

        // Tab: accept completion, or eat the key (never insert \t)
        if (keyEvent->key() == Qt::Key_Tab) {
            if (!m_completionMatches.isEmpty()) {
                acceptCompletion();
            }
            return true;  // Always consume Tab — no tab characters in chat input
        }

        // Ctrl+Enter: send the text as it is
        const bool isEnter = keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter;
        if (isEnter && keyEvent->modifiers().testFlag(Qt::ControlModifier) && m_translation->isOn()) {
            const QString message = m_input->toMessageText().trimmed();
            if (!message.isEmpty()) send(message);
            return true;
        }

        // Escape: clear completion
        if (keyEvent->key() == Qt::Key_Escape) {
            if (!m_input->ghostText().isEmpty() || !m_completionMatches.isEmpty()) {
                clearCompletionState();
                return true;
            }
            if (m_translation->cancel()) return true;
        }
    }

    return QWidget::eventFilter(obj, event);
}

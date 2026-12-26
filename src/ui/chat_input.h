#ifndef CHAT_INPUT_H
#define CHAT_INPUT_H

#include <QWidget>
#include <QTextEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPointer>
#include <QTextObjectInterface>
#include "core/models/channel_key.h"
#include "core/models/platform_type.h"
#include "core/models/emote.h"

class EmotePicker;
class InputTranslation;

// Custom object type ID for inline emotes
enum { EmoteObjectType = QTextFormat::UserObject + 1 };

// Custom format properties for emote objects
enum EmoteProperty {
    EmoteCode = QTextFormat::UserProperty + 1,
    EmoteUrl  = QTextFormat::UserProperty + 2
};

// QTextObjectInterface that makes inline emotes have identical line metrics to text.
// Reports ascent-only height to Qt's layout engine so it matches font ascent,
// then draws the emote at full visual size (extending into descent area).
class EmoteObjectInterface : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
public:
    explicit EmoteObjectInterface(QObject* parent = nullptr) : QObject(parent) {}
    QSizeF intrinsicSize(QTextDocument* doc, int posInDocument, const QTextFormat& format) override;
    void drawObject(QPainter* painter, const QRectF& rect, QTextDocument* doc,
                    int posInDocument, const QTextFormat& format) override;
};

// QTextEdit subclass that behaves as a single-line input with ghost text and inline emote images
class EmoteTextEdit : public QTextEdit {
    Q_OBJECT
public:
    explicit EmoteTextEdit(QWidget* parent = nullptr);

    // Ghost text (inline completion hint)
    void setGhostText(const QString& text);
    void clearGhostText();
    QString ghostText() const { return m_ghostText; }

    // Rich mode (inline emote images vs plain text)
    bool richMode() const { return m_richMode; }
    void setRichMode(bool enabled);

    // Insert emote as inline image at cursor
    void insertEmoteImage(const Emote& emote, const QPixmap& pixmap);

    // Replace images<>text for mode switching
    void replaceEmoteImagesWithText();
    void replaceEmoteTextWithImages(const QString& channelId, int accountId);

    // Extract plain text with emote codes restored (for sending)
    QString toMessageText() const;

    // Below the text, inside the border. The box grows by its height. Null: none
    void setFooter(QWidget* footer);
    void updateFooter();

    int cursorPosition() const;
    int emoteDisplayHeight() const;

signals:
    void returnPressed();
    void textEdited();
    void richModeChanged(bool enabled);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool canInsertFromMimeData(const QMimeData* source) const override;
    void insertFromMimeData(const QMimeData* source) override;

private:
    void positionToggleButton();
    void placeFooter();
    void updateToggleIcon();

    QString m_ghostText;
    bool m_richMode = true;
    QPushButton* m_toggleButton;
    bool m_suppressTextEdited = false;
    QPointer<QWidget> m_footer;
};

class ChatInput : public QWidget {
    Q_OBJECT

public:
    explicit ChatInput(QWidget* parent = nullptr);

    void setEnabled(bool enabled);
    void setAnonymous(bool anonymous);
    void setReplyTo(const QString& messageId, const QString& username);
    void clearReply();
    void insertMention(const QString& username);
    void setChannelId(const QString& channelId);
    void setAccountId(int accountId);
    void setPlatform(PlatformType platform);
    // Messages can be translated once it is known where they go
    void setChannel(const ChannelKey& channel, const QString& channelName);

    QString text() const;
    void setText(const QString& text);
    bool isEmote(const QString& word) const;
    void clear();
    void setFocus();

signals:
    void messageSubmitted(const QString& message);
    void replySubmitted(const QString& message, const QString& replyToId);
    void replyCancelled();

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    void onSendClicked();
    void onReturnPressed();
    void onEmoteButtonClicked();
    void onEmoteSelected(const QString& emoteCode);
    void updateCompletions();

private:
    void send(const QString& message);
    void trackEmoteUsage(const QString& message);
    void acceptCompletion();
    void clearCompletionState();
    QString currentWord(int* outWordStart = nullptr) const;
    void insertEmoteAtCursor(const Emote& emote);

    QHBoxLayout* m_layout;
    EmoteTextEdit* m_input;
    QPushButton* m_emoteButton;
    QPushButton* m_sendButton;
    QWidget* m_replyWidget;
    QLabel* m_replyLabel;
    QPushButton* m_cancelReplyButton;

    EmotePicker* m_emotePicker;
    InputTranslation* m_translation;
    QString m_channelId;
    int m_accountId = 0;
    QString m_replyToId;
    QString m_replyToUsername;

    // Emote autocomplete state
    QList<Emote> m_completionMatches;
    int m_completionIndex = -1;
    QString m_completionPrefix;
    int m_completionWordStart = -1;
    bool m_tabCycling = false;
    bool m_suppressUpdate = false;
};

#endif // CHAT_INPUT_H

#ifndef CHAT_PAINT_VIEW_H
#define CHAT_PAINT_VIEW_H

#include <QWidget>
#include <QScrollBar>
#include <QHash>
#include <QTimer>
#include <QSet>
#include <QPointer>
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "ui/split/split_tree.h"

class MessageLayout;
class MessageLayoutElement;
class QMovie;
class QPushButton;

// Selection state - uses message IDs to survive message additions/removals
struct Selection {
    QString messageStartId;      // ID of first message in selection
    QString messageEndId;        // ID of last message in selection
    int charStartIndex = 0;      // Character index in start message
    int charEndIndex = 0;        // Character index in end message

    bool isValid() const { return !messageStartId.isEmpty() && !messageEndId.isEmpty(); }
    void clear() {
        messageStartId.clear();
        messageEndId.clear();
        charStartIndex = charEndIndex = 0;
    }
};

// Custom painted chat view with virtual scrolling
class ChatPaintView : public QWidget {
    Q_OBJECT

public:
    explicit ChatPaintView(QWidget* parent = nullptr);
    ~ChatPaintView();

    int messageCount() const { return m_messages.size(); }

    // Message management
    void addMessage(const ChatMessage& message);
    void deleteMessage(const QString& messageId);
    void setTranslation(const QString& messageId, const QString& translation);
    void clearMessages();
    // Keeps the message with keepId at its place in the view, or else the topmost one
    void refreshMessages(const QList<ChatMessage>& messages, const QString& keepId = {});

    // Handle chat events
    void handleEvent(const ChatEvent& event);

    // Settings
    void setMessageLimit(int limit);
    void setEmoteSize(int size);
    void setFontSize(int size);
    void setShowTimestamps(bool show);
    void setShowBadges(bool show);
    void setChannelName(const QString& channelName) { m_channelName = channelName; }
    // For lists that aren't a running chat: keeps every message and never shows "Chat paused"
    void setStaticList(bool staticList) { m_staticList = staticList; }
    void setMessagesClickable(bool clickable) { m_messagesClickable = clickable; }
    // Offers a button on the hovered row to show or hide the messages around it
    void enableContextButton();
    // Messages that are only there as context, and those whose context is shown
    void setContextRows(const QSet<QString>& contextIds, const QSet<QString>& expandedIds);

    // Scroll control
    void scrollToBottom();
    bool isAtBottom() const;
    void setCanReply(bool canReply) { m_canReply = canReply; }
    // Brings the message into view and marks it for a moment. Returns false if it is gone.
    bool scrollToMessage(const QString& messageId);

    // Messages that contain the text, oldest first, with their position in the view
    struct FoundMessage {
        QString id;
        int y;
    };
    QList<FoundMessage> findMessages(const QString& text) const;
    // Marks the text wherever it is visible, and the row of the current message
    void setFound(const QString& text, const QString& currentId);
    // Scrolls to the message unless it is already visible below the given height
    void bringIntoView(const QString& messageId, int top);

    // Where widgets over the messages begin. In full screen the header of the pane is above that
    int controlsTop() const { return m_controlsTop; }
    void setControlsTop(int top);

signals:
    void messagesChanged();
    void controlsTopChanged();
    // Sender of a message or a mentioned user
    void usernameClicked(const QString& username, const QPoint& globalPos);
    void messageClicked(const QString& messageId);  // Only with setMessagesClickable()
    void contextClicked(const QString& messageId);  // Only with enableContextButton()
    void replyClicked(const QString& messageId, const QString& username);
    void linkClicked(const QString& url);
    void dropReceived(QDropEvent* event, DropZone zone);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onScrollValueChanged(int value);
    void onAnimationFrame();
    void onImageLoaded(const QUrl& url, const QPixmap& pixmap);
    void onAnimationLoaded(const QUrl& url, QMovie* movie);
    void onBadgesLoaded();

private:
    // Layout management
    void relayoutAllMessages();
    void updateScrollBar();
    void enforceMessageLimit();

    // Scroll helpers
    struct ScrollAnchor {
        QString messageId;  // Topmost visible message
        int offset = 0;     // Pixels of it hidden above the viewport
    };
    int maxScrollOffset() const { return qMax(0, m_totalHeight - height()); }
    void scrollByUser(int target);  // Pauses auto-scroll when moving up, resumes at the bottom
    void updateResumeButton();
    ScrollAnchor topAnchor() const;
    void restoreAnchor(const ScrollAnchor& anchor);
    void layoutNow(MessageLayout* layout);
    void placeMessage(int index, int y);  // Scrolls so that the message starts at y
    void updateContextButton();

    // Login or name of the user behind a clickable element, else empty
    QString userOfElement(const MessageLayout* layout, MessageLayoutElement* element) const;

    // Selection helpers
    void updateSelection(const QPoint& pos);
    void copySelection();
    QString getSelectedText() const;
    QPair<int, int> hitTest(const QPoint& pos) const;  // Returns (messageIndex, localY)
    int findMessageIndex(const QString& messageId) const;  // Find index by ID, returns -1 if not found

    // Animation support
    void updateAnimations();
    void trackAnimation(QMovie* movie);

    // Batching support
    void processPendingMessages();
    void scheduleUpdate();

    // Drop zone detection
    DropZone detectDropZone(const QPoint& pos) const;

    // Message storage
    QList<MessageLayout*> m_messages;
    QHash<QString, MessageLayout*> m_messageMap;

    // Scroll state
    QScrollBar* m_scrollBar;
    int m_scrollOffset = 0;
    int m_totalHeight = 0;
    bool m_autoScroll = true;  // false while paused, i.e. the user scrolled up to read
    static const int MAX_PAUSED_BACKLOG = 5000;  // Messages kept beyond the limit while paused
    QPushButton* m_resumeButton;  // Shown while paused, jumps to the bottom
    int m_newWhilePaused = 0;

    // Selection state
    Selection m_selection;
    bool m_isSelecting = false;
    QPoint m_selectionStartPoint;
    QString m_selectionAnchorMessageId;
    int m_selectionAnchorChar = 0;

    // Hover state
    int m_hoverMessageIndex = -1;
    MessageLayoutElement* m_hoverElement = nullptr;

    // Settings
    int m_messageLimit = 500;
    int m_emoteSize = 28;
    int m_fontSize = 10;
    bool m_showTimestamps = true;
    bool m_showBadges = true;
    QString m_channelName;  // Current channel name for badge lookups
    bool m_staticList = false;
    bool m_messagesClickable = false;
    QPushButton* m_contextButton = nullptr;  // On the hovered row
    QString m_contextButtonId;
    QPoint m_mousePosition{-1, -1};  // Outside the view if negative
    QSet<QString> m_contextIds;
    QSet<QString> m_expandedIds;
    QString m_foundText;
    QString m_foundId;
    QString m_markedMessageId;  // Briefly highlighted after jumping to it

    // Animation support
    QTimer* m_animationTimer;
    QSet<QString> m_activeAnimationUrls;  // URLs of active animations (safe against movie eviction)
    QHash<QString, QPointer<QMovie>> m_animationMovieCache;  // Cached movie pointers (avoids mutex per frame)
    QHash<QString, int> m_lastFrameNumbers;  // Track frame changes by URL to avoid unnecessary repaints
    int m_animationFrameCount = 0;  // Counter for periodic updateAnimations() calls

    // Batching support
    QList<ChatMessage> m_pendingMessages;
    QTimer* m_batchTimer;
    bool m_updatePending = false;
    static const int BATCH_INTERVAL_MS = 50;  // Process messages every 50ms

    // Drop indicator for split view
    DropZone m_currentDropZone = DropZone::None;

    bool m_canReply = true;
    int m_controlsTop = 0;
};

#endif // CHAT_PAINT_VIEW_H

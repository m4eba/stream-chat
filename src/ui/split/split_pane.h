#ifndef SPLIT_PANE_H
#define SPLIT_PANE_H

#include <QWidget>
#include <QVBoxLayout>
#include <QUuid>
#include <QMimeData>
#include "split_tree.h"
#include "split_pane_header.h"
#include "ui/chat_widget.h"
#ifdef HAVE_MULTIMEDIA
#include "embedded_player_widget.h"
#endif

class SplitPane : public QWidget
{
    Q_OBJECT

public:
    explicit SplitPane(const QUuid& nodeId, const ConnectionKey& key,
                       const QString& channelName,
                       PaneContentType contentType = PaneContentType::Chat,
                       QWidget* parent = nullptr);
    ~SplitPane();

    QUuid nodeId() const { return m_nodeId; }
    ConnectionKey connectionKey() const { return m_connectionKey; }
    QString channelName() const { return m_channelName; }
    PaneContentType contentType() const { return m_contentType; }

    // Content widget accessors (returns nullptr if wrong type)
    ChatWidget* chatWidget() const;
    // Pane that shows this chat right now, in the preferred window if there are several
    static SplitPane* findVisibleChat(const ConnectionKey& key, QWidget* preferredWindow);
#ifdef HAVE_MULTIMEDIA
    EmbeddedPlayerWidget* embeddedPlayerWidget() const;
#endif

    void setHeaderVisible(bool visible);
    void setLive(bool live);

    // Generate unique subscriber ID from node UUID
    int subscriberId() const;

signals:
    void closeRequested(const QUuid& nodeId);
    void playRequested(const ConnectionKey& key, const QString& channelName);
    void splitRequested(const QUuid& nodeId, SplitDirection direction, const ConnectionKey& newKey,
                        const QString& newChannelName, bool insertFirst, const QUuid& sourceNodeId = QUuid(),
                        PaneContentType contentType = PaneContentType::Chat);
    void replaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName,
                          const QUuid& sourceNodeId = QUuid(), PaneContentType contentType = PaneContentType::Chat);
    void tabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst);
    void dragStarted(const QUuid& nodeId);
    void dragCompletedWithMove(const QUuid& nodeId);  // Pane was moved to another window
    void queryChanged(const QUuid& nodeId, const ConnectionKey& newKey);  // Query panes only

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private slots:
    void onMessageReceived(const ConnectionKey& key, const ChatMessage& message);
    void onEventReceived(const ConnectionKey& key, ChatEventPtr event);
    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void onMessagesUpdated(const ConnectionKey& key);

private:
    void setupChatContent();
    void setupQueryContent();
#ifdef HAVE_MULTIMEDIA
    void setupVideoContent();
#endif
    DropZone detectDropZone(const QPoint& pos) const;
    bool extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName,
                         int& sourceTabDbId, QUuid& sourceNodeId, PaneContentType& contentType) const;
    void handleDropWithZone(QDropEvent* event, DropZone zone);

    QUuid m_nodeId;
    ConnectionKey m_connectionKey;
    QString m_channelName;
    PaneContentType m_contentType;

    SplitPaneHeader* m_header;
    QWidget* m_contentWidget;  // ChatWidget, QueryView or EmbeddedPlayerWidget
    QVBoxLayout* m_layout;

    DropZone m_currentDropZone = DropZone::None;
    bool m_headerVisible = true;
};

#endif // SPLIT_PANE_H

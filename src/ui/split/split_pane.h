#ifndef SPLIT_PANE_H
#define SPLIT_PANE_H

#include <QWidget>
#include <QVBoxLayout>
#include <QUuid>
#include <QMimeData>
#include "split_tree.h"
#include "split_pane_header.h"
#include "ui/chat_widget.h"

class SplitPane : public QWidget
{
    Q_OBJECT

public:
    explicit SplitPane(const QUuid& nodeId, const ConnectionKey& key,
                       const QString& channelName, QWidget* parent = nullptr);
    ~SplitPane();

    QUuid nodeId() const { return m_nodeId; }
    ConnectionKey connectionKey() const { return m_connectionKey; }
    QString channelName() const { return m_channelName; }
    ChatWidget* chatWidget() const { return m_chatWidget; }

    void setHeaderVisible(bool visible);
    void setLive(bool live);

    // Generate unique subscriber ID from node UUID
    int subscriberId() const;

signals:
    void closeRequested(const QUuid& nodeId);
    void playRequested(const ConnectionKey& key, const QString& channelName);
    void splitRequested(const QUuid& nodeId, SplitDirection direction, const ConnectionKey& newKey,
                        const QString& newChannelName, bool insertFirst, const QUuid& sourceNodeId = QUuid());
    void replaceRequested(const QUuid& nodeId, const ConnectionKey& newKey, const QString& newChannelName,
                          const QUuid& sourceNodeId = QUuid());
    void tabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst);
    void dragStarted(const QUuid& nodeId);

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
    DropZone detectDropZone(const QPoint& pos) const;
    bool extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName,
                         int& sourceTabDbId, QUuid& sourceNodeId) const;
    void handleDropWithZone(QDropEvent* event, DropZone zone);

    QUuid m_nodeId;
    ConnectionKey m_connectionKey;
    QString m_channelName;

    SplitPaneHeader* m_header;
    ChatWidget* m_chatWidget;
    QVBoxLayout* m_layout;

    DropZone m_currentDropZone = DropZone::None;
    bool m_headerVisible = true;
};

#endif // SPLIT_PANE_H

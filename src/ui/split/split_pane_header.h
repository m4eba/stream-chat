#ifndef SPLIT_PANE_HEADER_H
#define SPLIT_PANE_HEADER_H

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QPoint>
#include <QUuid>
#include "services/chat_connection_manager.h"
#include "split_tree.h"
#include "ui/account_icon.h"
#include "ui/play_button.h"

class SplitPaneHeader : public QWidget
{
    Q_OBJECT

public:
    explicit SplitPaneHeader(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName,
                              PaneContentType contentType = PaneContentType::Chat, QWidget* parent = nullptr);

    QUuid nodeId() const { return m_nodeId; }
    ConnectionKey connectionKey() const { return m_connectionKey; }
    PaneContentType contentType() const { return m_contentType; }
    void setChannelName(const QString& name);
    void setConnectionState(ConnectionState state);
    void setLive(bool live);
    // Whether the tab shows other panes next to this one
    void setCombined(bool combined);

signals:
    void closeRequested();
    void playRequested();
    void dragStarted(const ConnectionKey& key, const QString& channelName);
    void dragCompletedWithMove(const QUuid& nodeId);  // Emitted when pane was moved to another window

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateDisplay();
    void refreshFromStore();
    void addTranslateButton();
    void updateTranslateButton();

    QUuid m_nodeId;
    ConnectionKey m_connectionKey;
    QString m_channelName;
    PaneContentType m_contentType;
    ConnectionState m_connectionState = ConnectionState::Disconnected;
    bool m_isLive = false;
    int m_viewerCount = 0;
    bool m_isCombined = false;

    QWidget* m_liveDot;
    QLabel* m_titleLabel;
    AccountIcon* m_accountIcon = nullptr;
    QLabel* m_viewersLabel;
    PlayButton* m_playButton;
    QPushButton* m_translateButton = nullptr;  // Only in chats
    QPushButton* m_closeButton;

    QPoint m_dragStartPos;
    bool m_isDragging = false;
};

#endif // SPLIT_PANE_HEADER_H

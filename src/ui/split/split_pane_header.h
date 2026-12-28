#ifndef SPLIT_PANE_HEADER_H
#define SPLIT_PANE_HEADER_H

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QPoint>
#include <QUuid>
#include "core/models/connection_state.h"
#include "core/models/view_key.h"
#include "ui/account_icon.h"
#include "ui/play_button.h"

class SplitPaneHeader : public QWidget
{
    Q_OBJECT

public:
    explicit SplitPaneHeader(const QUuid& nodeId, const ViewKey& view, const QString& channelName,
                             QWidget* parent = nullptr);

    // Another view of the same type
    void setView(const ViewKey& view);
    // Puts them after the title
    void addWidgets(const QList<QWidget*>& widgets);
    // Puts them before the close button
    void addActions(const QList<QWidget*>& widgets);
    void setConnectionState(ConnectionState state);
    void setLive(bool live);
    // Whether the tab shows other panes next to this one
    void setCombined(bool combined);

signals:
    void closeRequested();
    void playRequested();
    void dragCompletedWithMove(const QUuid& nodeId);  // Emitted when pane was moved to another window
    void droppedOutside(const QUuid& nodeId, const QPoint& globalPos);  // Outside all our windows

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateDisplay();
    void refreshFromStore();

    QUuid m_nodeId;
    ViewKey m_view;
    QString m_channelName;
    ConnectionState m_connectionState = ConnectionState::Disconnected;
    bool m_isLive = false;
    int m_viewerCount = 0;
    bool m_isCombined = false;

    QWidget* m_liveDot;
    QLabel* m_titleLabel;
    AccountIcon* m_accountIcon = nullptr;
    QLabel* m_viewersLabel;
    PlayButton* m_playButton;
    QPushButton* m_closeButton;

    QPoint m_dragStartPos;
    bool m_isDragging = false;
};

#endif // SPLIT_PANE_HEADER_H

#ifndef SPLIT_PANE_H
#define SPLIT_PANE_H

#include <QUuid>
#include <QWidget>
#include "pane_view.h"
#include "split_pane_header.h"
#include "split_tree.h"
#include "view_drag.h"

// Header, drop zones and the widget of one view, which its ViewType creates
class SplitPane : public QWidget
{
    Q_OBJECT

public:
    explicit SplitPane(const QUuid& nodeId, const ViewKey& view, const QString& channelName,
                       QWidget* parent = nullptr);

    QUuid nodeId() const { return m_nodeId; }
    ViewKey view() const { return m_view; }
    QString title() const;
    // Null if this version doesn't have the view; the pane then says so
    PaneView* widget() const { return m_widget; }

    void setCombined(bool combined) { m_header->setCombined(combined); }
    // Over the view instead of above it, and hidden until showHeader()
    void setHeaderFloats(bool floats);
    void showHeader(bool isShown);
    bool hasControlsAt(const QPoint& globalPos) const;

signals:
    void closeRequested(const QUuid& nodeId);
    void viewChanged(const QUuid& nodeId, const ViewKey& view);
    void playRequested(const ConnectionKey& key, const QString& channelName);
    void splitRequested(const QUuid& nodeId, SplitDirection direction, const DraggedView& dragged, bool insertFirst);
    void replaceRequested(const QUuid& nodeId, const DraggedView& dragged);
    void tabMergeRequested(const QUuid& nodeId, int sourceTabDbId, SplitDirection direction, bool insertFirst);
    void dragCompletedWithMove(const QUuid& nodeId);  // Pane was moved to another window
    void droppedOutside(const QUuid& nodeId, const QPoint& globalPos);  // Outside all our windows

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QWidget* createWidget();
    void followLiveStatus();
    DropZone detectDropZone(const QPoint& pos) const;
    void setDropZone(DropZone zone);
    void handleDropWithZone(QDropEvent* event, DropZone zone);

    QUuid m_nodeId;
    ViewKey m_view;
    QString m_channelName;

    SplitPaneHeader* m_header;
    PaneView* m_widget = nullptr;
    bool m_headerFloats = false;

    DropZone m_currentDropZone = DropZone::None;
};

#endif // SPLIT_PANE_H

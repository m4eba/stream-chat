#ifndef PANE_VIEW_H
#define PANE_VIEW_H

#include <QList>
#include <QWidget>
#include "core/models/connection_state.h"
#include "core/models/view_key.h"
#include "split_tree.h"

class QDropEvent;

// Base of everything a SplitPane can show below its header. It's deleted and built anew when the
// user switches tabs, so anything worth keeping belongs into ViewType::session.
class PaneView : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    // Shown in the header
    ConnectionState connectionState() const { return m_connectionState; }

    // Buttons or icons for the header, after the title. Asked for once; the header owns them
    virtual QList<QWidget*> headerWidgets() { return {}; }
    // The same for the right side, before the close button
    virtual QList<QWidget*> headerActions() { return {}; }
    // In full screen the header covers the top of the view, and shows and hides with the mouse. Views that
    // have controls over their content do the same with them here, below `top`
    virtual void showControls(bool isShown, int top)
    {
        Q_UNUSED(isShown)
        Q_UNUSED(top)
    }
    // If such controls are visible there. They stay while the mouse rests on them
    virtual bool hasControlsAt(const QPoint& globalPos) const
    {
        Q_UNUSED(globalPos)
        return false;
    }

    // Such a view keeps its header above it in full screen, which would cover the controls
    virtual bool hasControlsAtTop() const { return false; }

    // Views that have windows of their own go on there. Others return false, and open in a new chat window
    virtual bool moveToOwnWindow(const QPoint& globalPos)
    {
        Q_UNUSED(globalPos)
        return false;
    }

signals:
    // The view now shows something else, e.g. another search. The pane stays as it is and is saved
    void keyChanged(const ViewKey& key);
    void connectionStateChanged(ConnectionState state);
    // Only views that handle drags themselves need it, to show their own drop zones
    void dropReceived(QDropEvent* event, DropZone zone);
    void closeRequested();

protected:
    void setConnectionState(ConnectionState state)
    {
        m_connectionState = state;
        emit connectionStateChanged(state);
    }

private:
    ConnectionState m_connectionState = ConnectionState::Disconnected;
};

#endif // PANE_VIEW_H

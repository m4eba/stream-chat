#include "flow_tab_bar.h"
#include "services/chat_tab_manager.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QPainter>
#include <QKeyEvent>
#include <QTimer>

namespace {
class DragCancellation : public QObject {
public:
    bool cancelled = false;
protected:
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() == QEvent::KeyPress &&
            static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) cancelled = true;
        return false;
    }
};
}

// DraggableTabWidget implementation
DraggableTabWidget::DraggableTabWidget(FlowTabBar* tabBar, int dbId, QWidget* parent)
    : QWidget(parent)
    , m_tabBar(tabBar)
    , m_dbId(dbId)
{
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void DraggableTabWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_dragging = false;
    }
    QWidget::mousePressEvent(event);
}

void DraggableTabWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    m_dragging = true;

    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData;

    mimeData->setData("application/x-flowtab-dbid", QByteArray::number(m_dbId));

    // Also add channel data for split view drops
    Channel ch = m_tabBar->channelForTab(m_dbId);
    ConnectionKey connKey = m_tabBar->connectionKeyForTab(m_dbId);
    qDebug() << "[DraggableTabWidget] Starting drag: dbId=" << m_dbId
             << "channel=" << ch.name() << "connKey.channelId=" << connKey.channelId;
    if (!ch.name().isEmpty()) {
        QByteArray channelData;
        QDataStream stream(&channelData, QIODevice::WriteOnly);
        // Include full ConnectionKey for cross-window drops
        stream << m_dbId << ch.name() << ch.displayName() << static_cast<int>(ch.platform())
               << connKey.channelId << connKey.accountId << connKey.view;
        mimeData->setData("application/x-streamchat-channel", channelData);
    } else {
        qDebug() << "[DraggableTabWidget] Channel name empty, not adding channel MIME data";
    }

    drag->setMimeData(mimeData);

    // Create a pixmap of the tab for the drag visual
    QPixmap pixmap = grab();
    drag->setPixmap(pixmap);
    drag->setHotSpot(event->pos());

    m_tabBar->setDragging(true);
    DragCancellation cancellation;
    QTimer installFilter;
    installFilter.setSingleShot(true);
    // Install after Qt's drag filter so Escape is observed before Qt consumes it.
    connect(&installFilter, &QTimer::timeout, &cancellation,
            [&]() { qApp->installEventFilter(&cancellation); });
    installFilter.start(0);
    Qt::DropAction result = drag->exec(Qt::MoveAction | Qt::CopyAction);
    installFilter.stop();
    qApp->removeEventFilter(&cancellation);
    m_tabBar->setDragging(false);
    m_dragging = false;

    // Qt returns IgnoreAction for both Escape and an unhandled mouse release.
    if (result == Qt::IgnoreAction && !cancellation.cancelled) {
        QPoint globalPos = QCursor::pos();
        // Check if cursor is outside all application windows
        bool insideAnyWindow = false;
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (w->isVisible() && w->geometry().contains(globalPos)) {
                insideAnyWindow = true;
                break;
            }
        }
        if (!insideAnyWindow) {
            emit m_tabBar->tabDroppedOutside(m_dbId, globalPos);
        }
    } else if (result == Qt::MoveAction) {
        // Drop was accepted with move action
        // Check if drop was on this same tab bar (reorder) - if so, don't remove
        QPoint globalPos = QCursor::pos();
        QPoint localPos = m_tabBar->mapFromGlobal(globalPos);
        bool droppedOnSameBar = m_tabBar->rect().contains(localPos);

        if (!droppedOnSameBar) {
            // Tab was moved to another location - signal for removal
            emit m_tabBar->tabDragCompletedWithMove(m_dbId);
        }
    }
}

void DraggableTabWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_dragging && event->button() == Qt::LeftButton) {
        m_tabBar->setCurrentTab(m_dbId);
    }
    m_dragging = false;
    QWidget::mouseReleaseEvent(event);
}

void DraggableTabWidget::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    m_tabBar->setHoveredTab(m_dbId);
}

void DraggableTabWidget::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    m_tabBar->setHoveredTab(-1);
}

void FlowTabBar::dragEnterEvent(QDragEnterEvent* event)
{
    qDebug() << "[FlowTabBar] dragEnterEvent";
    if (event->mimeData()->hasFormat("application/x-flowtab-dbid") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel") ||
        event->mimeData()->hasFormat("application/x-streamchat-pane")) {
        qDebug() << "[FlowTabBar] Accepting drag";
        event->acceptProposedAction();
        m_isDragging = true;
    }
}

void FlowTabBar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-flowtab-dbid") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel") ||
        event->mimeData()->hasFormat("application/x-streamchat-pane")) {
        event->acceptProposedAction();
        int newDropIndex = dropPositionAtPoint(event->position().toPoint());
        if (newDropIndex != m_dropIndicatorIndex) {
            m_dropIndicatorIndex = newDropIndex;
            update();
        }
    }
}

void FlowTabBar::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_dropIndicatorIndex = -1;
    m_isDragging = false;
    update();
}

void FlowTabBar::dropEvent(QDropEvent* event)
{
    qDebug() << "[FlowTabBar] dropEvent received";
    int toPosition = dropPositionAtPoint(event->position().toPoint());

    m_dropIndicatorIndex = -1;
    m_isDragging = false;
    update();

    // Handle pane drop (create new tab from split pane)
    if (event->mimeData()->hasFormat("application/x-streamchat-pane")) {
        qDebug() << "[FlowTabBar] Has pane MIME, creating tab";
        QByteArray data = event->mimeData()->data("application/x-streamchat-pane");
        QDataStream stream(&data, QIODevice::ReadOnly);

        ConnectionKey paneKey;
        QString paneChannelName;
        QUuid sourceNodeId;
        int platform;
        stream >> platform >> paneKey.channelId >> paneKey.accountId >> paneChannelName;
        paneKey.platform = static_cast<PlatformType>(platform);

        // Try to read source nodeId (may not be present for sidebar drags)
        if (!stream.atEnd()) {
            int contentType;
            stream >> sourceNodeId >> contentType >> paneKey.view;
        }

        qDebug() << "[FlowTabBar] Emitting tabCreatedFromPane:" << paneChannelName << "platform:" << platform
                 << "sourceNodeId:" << (sourceNodeId.isNull() ? "null" : sourceNodeId.toString());
        emit tabCreatedFromPane(paneKey, paneChannelName, toPosition, sourceNodeId);
        event->acceptProposedAction();
        return;
    }

    // Handle tab reordering or cross-window drop
    int fromDbId = -1;
    QString channelName;
    ConnectionKey connectionKey;

    if (event->mimeData()->hasFormat("application/x-flowtab-dbid")) {
        fromDbId = event->mimeData()->data("application/x-flowtab-dbid").toInt();
    }

    // Also extract channel data for cross-window drops
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);
        int dbId;
        QString name, displayName;
        int platform;
        QString channelId;
        int accountId = 0;
        QString view;
        stream >> dbId >> name >> displayName >> platform;
        // Read the ConnectionKey fields if available (new format)
        if (!stream.atEnd()) {
            stream >> channelId >> accountId >> view;
        } else {
            channelId = name;  // Fallback for old format
        }
        if (fromDbId < 0) fromDbId = dbId;
        channelName = displayName.isEmpty() ? name : displayName;
        connectionKey.platform = static_cast<PlatformType>(platform);
        connectionKey.channelId = channelId;
        connectionKey.accountId = accountId;
        connectionKey.view = view;
    }

    if (fromDbId < 0) {
        return;
    }

    if (m_tabs.contains(fromDbId) && toPosition >= 0) {
        // Same window - reorder tabs
        int fromPos = m_tabOrder.indexOf(fromDbId);
        int actualTo = (fromPos < toPosition) ? toPosition - 1 : toPosition;
        if (actualTo < 0) actualTo = 0;
        if (actualTo >= m_tabOrder.size()) actualTo = m_tabOrder.size() - 1;
        moveTab(fromDbId, actualTo);
    } else if (!m_tabs.contains(fromDbId) && !channelName.isEmpty()) {
        // Cross-window drop - create new tab here
        // Check if Shift is held for copy (otherwise move)
        bool isCopy = (event->modifiers() & Qt::ShiftModifier);

        qDebug() << "[FlowTabBar] Cross-window drop check: fromDbId=" << fromDbId
                 << "channelName=" << channelName << "connectionKey.channelId=" << connectionKey.channelId;

        // Use ConnectionKey from MIME data (works for both MainWindow and ChatWindow tabs)
        // If not in MIME data, try to get from ChatTabManager (fallback for MainWindow tabs)
        if (connectionKey.channelId.isEmpty()) {
            const ChatTab* sourceTab = ChatTabManager::instance()->tab(fromDbId);
            if (sourceTab) {
                connectionKey = sourceTab->primaryConnectionKey();
                qDebug() << "[FlowTabBar] Fallback to ChatTabManager, got channelId=" << connectionKey.channelId;
            } else {
                qDebug() << "[FlowTabBar] ChatTabManager has no tab with dbId=" << fromDbId;
            }
        }

        if (!connectionKey.channelId.isEmpty()) {
            qDebug() << "[FlowTabBar] Cross-window drop, isCopy=" << isCopy << "channel=" << channelName;
            emit tabDroppedFromOtherWindow(fromDbId, connectionKey, channelName, toPosition, isCopy);
        }
    }

    event->acceptProposedAction();
}


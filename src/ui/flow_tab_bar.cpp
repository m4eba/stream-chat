#include "flow_tab_bar.h"
#include "services/chat_tab_manager.h"
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QPainter>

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
               << connKey.channelId << connKey.accountId;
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
    Qt::DropAction result = drag->exec(Qt::MoveAction | Qt::CopyAction);
    m_tabBar->setDragging(false);
    m_dragging = false;

    // If drag was ignored (dropped outside all valid drop targets), emit signal
    if (result == Qt::IgnoreAction) {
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

// FlowTabBar implementation
FlowTabBar::FlowTabBar(QWidget* parent)
    : QWidget(parent)
    , m_layout(new FlowLayout(this, 4, 6, 4))
{
    setLayout(m_layout);
    setAcceptDrops(true);
    setMouseTracking(true);

    // Sidebar collapsed buttons (hidden by default)
    QString btnStyle = R"(
        QPushButton {
            background: transparent;
            border: none;
            border-radius: 4px;
            padding: 4px;
        }
        QPushButton:hover {
            background-color: rgba(255, 255, 255, 0.1);
        }
    )";

    m_expandButton = new QPushButton(this);
    m_expandButton->setIcon(QIcon(":/icons/chevron-left.svg"));
    m_expandButton->setIconSize(QSize(16, 16));
    m_expandButton->setFixedSize(28, 28);
    m_expandButton->setCursor(Qt::PointingHandCursor);
    m_expandButton->setToolTip("Expand sidebar");
    m_expandButton->setStyleSheet(btnStyle);
    m_expandButton->hide();
    connect(m_expandButton, &QPushButton::clicked, this, &FlowTabBar::expandSidebarClicked);

    m_settingsButton = new QPushButton(QString::fromUtf8("\u2699"), this);
    m_settingsButton->setFixedSize(28, 28);
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setToolTip("Settings");
    m_settingsButton->setStyleSheet(
        "QPushButton { background: transparent; border: none; border-radius: 4px; "
        "color: #a1a1aa; font-size: 16px; padding: 4px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); color: #efeff1; }"
    );
    m_settingsButton->hide();
    connect(m_settingsButton, &QPushButton::clicked, this, &FlowTabBar::settingsClicked);

    m_layout->addWidget(m_expandButton);
    m_layout->addWidget(m_settingsButton);
}

void FlowTabBar::setCollapsedButtonsVisible(bool visible)
{
    m_expandButton->setVisible(visible);
    m_settingsButton->setVisible(visible);
}

void FlowTabBar::addTab(int dbId, const Channel& channel, const QColor& accountColor)
{
    TabData tab;
    tab.channel = channel;
    tab.isFavorite = channel.isFavorite();
    tab.accountColor = accountColor;

    // Container for tab button + close button
    tab.container = new DraggableTabWidget(this, dbId, this);
    QHBoxLayout* containerLayout = new QHBoxLayout(tab.container);
    containerLayout->setContentsMargins(6, 0, 2, 0);
    containerLayout->setSpacing(2);

    // Live indicator dot
    tab.liveIndicator = new QWidget(tab.container);
    tab.liveIndicator->setFixedSize(6, 6);
    tab.liveIndicator->setStyleSheet(
        "background-color: #eb0400; border-radius: 3px;"
    );
    tab.liveIndicator->setVisible(channel.isLive());

    // Button area with name and color underline
    QWidget* buttonArea = new QWidget(tab.container);
    buttonArea->setStyleSheet("background: transparent;");
    QVBoxLayout* buttonAreaLayout = new QVBoxLayout(buttonArea);
    buttonAreaLayout->setContentsMargins(0, 2, 0, 2);
    buttonAreaLayout->setSpacing(0);

    // Main tab button (just for the text)
    tab.button = new QPushButton(buttonArea);
    tab.button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    tab.button->setFocusPolicy(Qt::NoFocus);
    tab.button->setAttribute(Qt::WA_TransparentForMouseEvents);
    buttonAreaLayout->addWidget(tab.button);

    // Color indicator (underline under the name)
    tab.colorIndicator = new QWidget(buttonArea);
    tab.colorIndicator->setFixedHeight(2);
    if (accountColor.isValid()) {
        tab.colorIndicator->setStyleSheet(
            QString("background-color: %1;").arg(accountColor.name())
        );
    } else {
        tab.colorIndicator->setVisible(false);
    }
    buttonAreaLayout->addWidget(tab.colorIndicator);

    // Player button - hidden but kept for signal compatibility
    tab.playerButton = new QPushButton(tab.container);
    tab.playerButton->hide();

    // Close button with X icon
    tab.closeButton = new QPushButton(tab.container);
    tab.closeButton->setFixedSize(16, 16);
    tab.closeButton->setCursor(Qt::PointingHandCursor);
    tab.closeButton->setToolTip("Close tab");
    tab.closeButton->setText(QString::fromUtf8("\u2715"));

    containerLayout->addWidget(tab.liveIndicator);
    containerLayout->addWidget(buttonArea);
    containerLayout->addWidget(tab.closeButton);
    tab.container->setLayout(containerLayout);

    // Insert into hash and order
    m_tabs.insert(dbId, tab);
    m_tabOrder.append(dbId);

    updateTabStyle(dbId);
    m_layout->addWidget(tab.container);

    // Connect player button
    connect(tab.playerButton, &QPushButton::clicked, this, [this, dbId]() {
        emit openInPlayerRequested(dbId);
    });

    // Connect close button
    connect(tab.closeButton, &QPushButton::clicked, this, [this, dbId]() {
        emit tabCloseRequested(dbId);
    });

    // Context menu on the container
    tab.container->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tab.container, &QWidget::customContextMenuRequested, this, [this, dbId](const QPoint& pos) {
        if (!m_tabs.contains(dbId)) return;

        QMenu menu(this);

        QAction* renameAction = menu.addAction("Rename Tab");
        connect(renameAction, &QAction::triggered, this, [this, dbId]() {
            emit tabRenameRequested(dbId);
        });

        QAction* hideAction = menu.addAction("Hide Tab");
        connect(hideAction, &QAction::triggered, this, [this, dbId]() {
            emit tabHideRequested(dbId);
        });

        QAction* reconnectAction = menu.addAction("Reconnect");
        connect(reconnectAction, &QAction::triggered, this, [dbId]() {
            const ChatTab* t = ChatTabManager::instance()->tab(dbId);
            if (!t) return;
            auto* connMgr = ChatConnectionManager::instance();
            for (const ConnectionKey& key : t->connectionKeys()) {
                connMgr->reconnect(key);
            }
        });

        menu.addSeparator();

        QAction* closeAction = menu.addAction("Close Tab");
        connect(closeAction, &QAction::triggered, this, [this, dbId]() {
            emit tabCloseRequested(dbId);
        });

        menu.exec(m_tabs[dbId].container->mapToGlobal(pos));
    });

    if (m_currentTabId < 0) {
        setCurrentTab(dbId);
    }
}

void FlowTabBar::removeTab(int dbId)
{
    if (!m_tabs.contains(dbId)) return;

    TabData& tab = m_tabs[dbId];
    m_layout->removeWidget(tab.container);
    tab.container->deleteLater();
    m_tabs.remove(dbId);
    m_tabOrder.removeOne(dbId);

    // Update current tab
    if (m_currentTabId == dbId) {
        m_currentTabId = m_tabOrder.isEmpty() ? -1 : m_tabOrder.last();
        if (m_currentTabId >= 0) {
            updateTabStyle(m_currentTabId);
            emit currentChanged(m_currentTabId);
        }
    }
}

void FlowTabBar::updateTab(int dbId, const Channel& channel)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].channel = channel;
    m_tabs[dbId].isFavorite = channel.isFavorite();
    updateTabStyle(dbId);
}

void FlowTabBar::updateConnectionState(int dbId, ConnectionState state)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].connectionState = state;
    updateTabStyle(dbId);
}

void FlowTabBar::setTabFavorite(int dbId, bool favorite)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].isFavorite = favorite;
    updateTabStyle(dbId);
}

void FlowTabBar::setTabAccountColor(int dbId, const QColor& color)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].accountColor = color;
    TabData& tab = m_tabs[dbId];

    if (color.isValid()) {
        tab.colorIndicator->setStyleSheet(
            QString("background-color: %1;").arg(color.name())
        );
        tab.colorIndicator->setVisible(true);
    } else {
        tab.colorIndicator->setVisible(false);
    }
}

void FlowTabBar::setCurrentTab(int dbId)
{
    if (!m_tabs.contains(dbId)) return;
    if (dbId == m_currentTabId) return;

    int oldId = m_currentTabId;
    m_currentTabId = dbId;

    if (oldId >= 0 && m_tabs.contains(oldId)) {
        updateTabStyle(oldId);
    }
    updateTabStyle(dbId);

    emit currentChanged(dbId);
}

void FlowTabBar::setHoveredTab(int dbId)
{
    if (m_hoveredTabId == dbId) return;

    int oldHovered = m_hoveredTabId;
    m_hoveredTabId = dbId;

    if (oldHovered >= 0 && m_tabs.contains(oldHovered)) {
        updateTabStyle(oldHovered);
    }
    if (dbId >= 0 && m_tabs.contains(dbId)) {
        updateTabStyle(dbId);
    }
}

void FlowTabBar::setDragging(bool dragging)
{
    m_isDragging = dragging;
    if (!dragging) {
        m_dropIndicatorIndex = -1;
        update();
    }
}

int FlowTabBar::dbIdOfWidget(QWidget* widget) const
{
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it.value().container == widget) {
            return it.key();
        }
    }
    return -1;
}

void FlowTabBar::moveTab(int dbId, int newPosition)
{
    int oldPos = m_tabOrder.indexOf(dbId);
    if (oldPos < 0 || newPosition < 0 || newPosition >= m_tabOrder.size()) return;
    if (oldPos == newPosition) return;

    m_tabOrder.move(oldPos, newPosition);

    // Rebuild the layout to match new order
    while (m_layout->count() > 0) {
        m_layout->takeAt(0);
    }
    for (int id : m_tabOrder) {
        m_layout->addWidget(m_tabs[id].container);
    }

    // Update all tab styles
    for (int id : m_tabOrder) {
        updateTabStyle(id);
    }

    emit tabMoved(dbId, newPosition);
}

int FlowTabBar::dropPositionAtPoint(const QPoint& pos) const
{
    if (m_tabOrder.isEmpty()) return 0;

    // Find tabs on the same row as the cursor
    int firstPosInRow = -1;
    int lastPosInRow = -1;

    for (int i = 0; i < m_tabOrder.size(); ++i) {
        int id = m_tabOrder[i];
        QRect rect = m_tabs[id].container->geometry();

        if (pos.y() >= rect.top() && pos.y() <= rect.bottom()) {
            if (firstPosInRow < 0) {
                firstPosInRow = i;
            }
            lastPosInRow = i;
        } else if (firstPosInRow >= 0) {
            break;
        }
    }

    if (firstPosInRow < 0) {
        return m_tabOrder.size();
    }

    // Find insertion point based on x position
    for (int i = firstPosInRow; i <= lastPosInRow; ++i) {
        int id = m_tabOrder[i];
        QRect rect = m_tabs[id].container->geometry();

        if (pos.x() < rect.center().x()) {
            return i;
        }
    }

    return lastPosInRow + 1;
}

Channel FlowTabBar::channelForTab(int dbId) const
{
    if (!m_tabs.contains(dbId)) {
        return Channel();
    }
    return m_tabs[dbId].channel;
}

void FlowTabBar::setTabConnectionKey(int dbId, const ConnectionKey& key)
{
    if (m_tabs.contains(dbId)) {
        m_tabs[dbId].connectionKey = key;
    }
}

ConnectionKey FlowTabBar::connectionKeyForTab(int dbId) const
{
    if (!m_tabs.contains(dbId)) {
        return ConnectionKey();
    }
    return m_tabs[dbId].connectionKey;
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
            stream >> sourceNodeId;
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
        stream >> dbId >> name >> displayName >> platform;
        // Read the ConnectionKey fields if available (new format)
        if (!stream.atEnd()) {
            stream >> channelId >> accountId;
        } else {
            channelId = name;  // Fallback for old format
        }
        if (fromDbId < 0) fromDbId = dbId;
        channelName = displayName.isEmpty() ? name : displayName;
        connectionKey.platform = static_cast<PlatformType>(platform);
        connectionKey.channelId = channelId;
        connectionKey.accountId = accountId;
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

void FlowTabBar::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw drop indicator
    if (m_isDragging && m_dropIndicatorIndex >= 0) {
        int x = 0;
        int top = 0;
        int bottom = height();

        if (m_dropIndicatorIndex < m_tabOrder.size()) {
            int id = m_tabOrder[m_dropIndicatorIndex];
            QWidget* container = m_tabs[id].container;
            QRect rect = container->geometry();
            x = rect.left() - 3;
            top = rect.top();
            bottom = rect.bottom();
        } else if (!m_tabOrder.isEmpty()) {
            int lastId = m_tabOrder.last();
            QWidget* lastContainer = m_tabs[lastId].container;
            QRect rect = lastContainer->geometry();
            x = rect.right() + 3;
            top = rect.top();
            bottom = rect.bottom();
        }

        painter.setPen(QPen(QColor("#9147ff"), 3));
        painter.drawLine(x, top + 2, x, bottom - 2);

        painter.setBrush(QColor("#9147ff"));
        painter.setPen(Qt::NoPen);

        QPolygon topArrow;
        topArrow << QPoint(x - 5, top) << QPoint(x + 5, top) << QPoint(x, top + 6);
        painter.drawPolygon(topArrow);

        QPolygon bottomArrow;
        bottomArrow << QPoint(x - 5, bottom) << QPoint(x + 5, bottom) << QPoint(x, bottom - 6);
        painter.drawPolygon(bottomArrow);
    }
}

void FlowTabBar::updateTabStyle(int dbId)
{
    if (!m_tabs.contains(dbId)) return;

    TabData& tab = m_tabs[dbId];
    bool isSelected = (dbId == m_currentTabId);
    bool isHovered = (dbId == m_hoveredTabId);

    tab.button->setText(getTabText(dbId));
    tab.liveIndicator->setVisible(tab.channel.isLive());

    bool showCloseButton = isSelected || isHovered;

    QString containerStyle;
    if (isSelected) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: #2d2d35; "
            "   border: 1px solid #9147ff; "
            "   border-bottom: 2px solid #9147ff; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else if (isHovered) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: rgba(255, 255, 255, 0.06); "
            "   border: 1px solid #4d4d55; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: transparent; "
            "   border: 1px solid transparent; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    }
    tab.container->setStyleSheet(containerStyle);

    QString buttonStyle;
    if (isSelected) {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #ffffff; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 600; "
            "   text-align: left; "
            "}";
    } else {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #9d9da5; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 500; "
            "   text-align: left; "
            "}";
    }
    tab.button->setStyleSheet(buttonStyle);

    QString closeStyle;
    if (showCloseButton) {
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #7d7d85; "
            "   border: none; "
            "   border-radius: 8px; "
            "   font-size: 12px; "
            "   font-weight: bold; "
            "   padding: 0; "
            "   margin: 0; "
            "} "
            "QPushButton:hover { "
            "   background-color: rgba(255, 255, 255, 0.12); "
            "   color: #efeff1; "
            "}";
    } else {
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: transparent; "
            "   border: none; "
            "   padding: 0; "
            "   margin: 0; "
            "}";
    }
    tab.closeButton->setStyleSheet(closeStyle);
}

QString FlowTabBar::getTabText(int dbId) const
{
    if (!m_tabs.contains(dbId)) return QString();

    const TabData& tab = m_tabs[dbId];
    QString text = tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;

    if (tab.connectionState == ConnectionState::Error) {
        text += " !";
    }

    return text;
}

void FlowTabBar::setTabName(int dbId, const QString& name)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].customName = name;
    m_tabs[dbId].autoName = false;
    updateTabStyle(dbId);
}

void FlowTabBar::setAutoTabName(int dbId, const QStringList& channelNames, int maxLength)
{
    if (!m_tabs.contains(dbId)) return;

    // Don't overwrite user-set custom names
    if (!m_tabs[dbId].autoName && !m_tabs[dbId].customName.isEmpty()) return;

    QString newName = channelNames.join(", ");

    if (newName.length() > maxLength) {
        newName = newName.left(maxLength - 3) + "...";
    }

    m_tabs[dbId].customName = newName;
    m_tabs[dbId].autoName = true;
    updateTabStyle(dbId);
}

void FlowTabBar::clearAutoName(int dbId)
{
    if (!m_tabs.contains(dbId)) return;

    if (m_tabs[dbId].autoName) {
        m_tabs[dbId].customName.clear();
        m_tabs[dbId].autoName = false;
        updateTabStyle(dbId);
    }
}

bool FlowTabBar::isAutoName(int dbId) const
{
    if (!m_tabs.contains(dbId)) return false;
    return m_tabs[dbId].autoName;
}

QString FlowTabBar::tabName(int dbId) const
{
    if (!m_tabs.contains(dbId)) return QString();

    const TabData& tab = m_tabs[dbId];
    return tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;
}

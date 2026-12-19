#include "flow_tab_bar.h"
#include "app_menu.h"
#include "services/chat_tab_manager.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QPainter>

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
    m_expandButton->setObjectName("expandSidebar");
    m_expandButton->setIcon(QIcon(":/icons/chevron-left.svg"));
    m_expandButton->setIconSize(QSize(16, 16));
    m_expandButton->setFixedSize(28, 28);
    m_expandButton->setCursor(Qt::PointingHandCursor);
    m_expandButton->setToolTip("Expand sidebar");
    m_expandButton->setStyleSheet(btnStyle);
    m_expandButton->hide();
    connect(m_expandButton, &QPushButton::clicked, this, &FlowTabBar::expandSidebarClicked);

    m_settingsButton = new QPushButton(this);
    m_settingsButton->setIcon(QIcon(":/icons/settings.svg"));
    m_settingsButton->setIconSize(QSize(16, 16));
    m_settingsButton->setFixedSize(28, 28);
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setToolTip("Settings");
    m_settingsButton->setStyleSheet(btnStyle);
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

void FlowTabBar::addTab(int dbId, const Channel& channel)
{
    TabData tab;
    tab.channel = channel;
    tab.isFavorite = channel.isFavorite();

    // Container for tab button + close button
    tab.container = new DraggableTabWidget(this, dbId, this);
    QHBoxLayout* containerLayout = new QHBoxLayout(tab.container);
    containerLayout->setContentsMargins(6, 0, 2, 0);
    containerLayout->setSpacing(2);

    // Live indicator dot
    tab.liveIndicator = new ChannelLiveIndicator(channel, tab.container);

    tab.queryIcon = new QLabel(tab.container);
    tab.queryIcon->setObjectName("tabQueryIcon");
    tab.queryIcon->setAttribute(Qt::WA_TransparentForMouseEvents);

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
    tab.underline = new TabUnderline(buttonArea);
    buttonAreaLayout->addWidget(tab.underline);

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
    containerLayout->addWidget(tab.queryIcon);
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

        AppMenu menu(this);

        QAction* renameAction = menu.addAction("Rename Tab");
        connect(renameAction, &QAction::triggered, this, [this, dbId]() {
            emit tabRenameRequested(dbId);
        });

        // A search or filter has no connection, and only channels can bring a hidden tab back
        const ChatTab* chatTab = ChatTabManager::instance()->tab(dbId);
        if (!chatTab || !chatTab->isQueryOnly()) {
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
        }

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

void FlowTabBar::setTabAccountColors(int dbId, const QList<QColor>& colors)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].accountColors = colors;
    updateUnderline(m_tabs[dbId], dbId == m_currentTabId);
}

void FlowTabBar::addTabActivity(int dbId, TabActivity activity)
{
    if (!m_tabs.contains(dbId) || dbId == m_currentTabId || m_tabs[dbId].activity >= activity) return;

    m_tabs[dbId].activity = activity;
    updateTabStyle(dbId);
}

QList<TabUnderline::Segment> FlowTabBar::tabUnderline(int dbId) const
{
    return m_tabs.contains(dbId) ? m_tabs[dbId].underline->segments() : QList<TabUnderline::Segment>();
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
    m_layout->addWidget(m_expandButton);
    m_layout->addWidget(m_settingsButton);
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
        updateTabStyle(dbId);
    }
}

void FlowTabBar::setTabChannels(int dbId, const QList<ChannelKey>& channels)
{
    if (m_tabs.contains(dbId)) m_tabs[dbId].liveIndicator->setChannels(channels);
}

ConnectionKey FlowTabBar::connectionKeyForTab(int dbId) const
{
    if (!m_tabs.contains(dbId)) {
        return ConnectionKey();
    }
    return m_tabs[dbId].connectionKey;
}

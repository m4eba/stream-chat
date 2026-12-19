#include "tab_chat_widget.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/mention_detector.h"
#include <QLabel>

TabChatWidget::TabChatWidget(const QString& widgetId, bool showSidebarButtons, QWidget* parent)
    : QWidget(parent)
    , m_widgetId(widgetId)
    , m_showSidebarButtons(showSidebarButtons)
    , m_mentions(new MentionDetector(this))
{
    setupUi();
    setupConnections();
}

TabChatWidget::~TabChatWidget()
{
}

void TabChatWidget::setupUi()
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Tab bar
    m_tabBar = new FlowTabBar(this);
    m_tabBar->setCollapsedButtonsVisible(false);  // Parent controls this
    m_layout->addWidget(m_tabBar);

    // Split container
    m_splitContainer = new SplitContainer(this);
    m_layout->addWidget(m_splitContainer, 1);

    // Empty state
    m_emptyState = new QLabel("No channels open.", this);
    qobject_cast<QLabel*>(m_emptyState)->setAlignment(Qt::AlignCenter);
    m_emptyState->setStyleSheet("color: #888888; font-size: 14px;");
    m_splitContainer->setEmptyStateWidget(m_emptyState);
}

void TabChatWidget::setupConnections()
{
    // Tab bar signals → forward to parent
    connect(m_tabBar, &FlowTabBar::tabCloseRequested, this, &TabChatWidget::tabCloseRequested);
    connect(m_tabBar, &FlowTabBar::tabHideRequested, this, &TabChatWidget::tabHideRequested);
    connect(m_tabBar, &FlowTabBar::currentChanged, this, &TabChatWidget::onCurrentChanged);
    connect(m_tabBar, &FlowTabBar::tabMoved, this, &TabChatWidget::tabMoved);
    connect(m_tabBar, &FlowTabBar::tabRenameRequested, this, &TabChatWidget::tabRenameRequested);
    connect(m_tabBar, &FlowTabBar::favoriteToggled, this, &TabChatWidget::favoriteToggled);
    connect(m_tabBar, &FlowTabBar::openInPlayerRequested, this, &TabChatWidget::openInPlayerRequested);

    // Tab bar drag-drop
    connect(m_tabBar, &FlowTabBar::tabCreatedFromPane, this, &TabChatWidget::tabCreatedFromDrop);
    connect(m_tabBar, &FlowTabBar::tabDroppedFromOtherWindow, this, &TabChatWidget::tabDroppedFromOtherWindow);
    connect(m_tabBar, &FlowTabBar::tabDragCompletedWithMove, this, &TabChatWidget::tabDragCompletedWithMove);
    connect(m_tabBar, &FlowTabBar::tabDroppedOutside, this, [this](int dbId, const QPoint& globalPos) {
        // Get connection info for this tab
        const ChatTab* tab = ChatTabManager::instance()->tab(dbId);
        if (tab) {
            ConnectionKey key = tab->primaryConnectionKey();
            Channel channel = ChatTabManager::instance()->getChannelForConnection(key);
            emit tabDroppedOutside(dbId, key, channel.displayName(), globalPos);
        }
    });

    // Split container signals → forward to parent
    connect(m_splitContainer, &SplitContainer::splitLayoutChanged, this, &TabChatWidget::splitLayoutChanged);
    connect(m_splitContainer, &SplitContainer::splitStructureChanged, this, &TabChatWidget::splitStructureChanged);
    connect(m_splitContainer, &SplitContainer::lastPaneClosed, this, &TabChatWidget::lastPaneClosed);
    connect(m_splitContainer, &SplitContainer::paneReturnedToTabBar, this, &TabChatWidget::paneReturnedToTabBar);

    connect(ChatTabManager::instance(), &ChatTabManager::messageReceived, this, &TabChatWidget::onMessageReceived);
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, [this]() {
        for (int tabId : m_tabBar->tabIds()) updateAccountColors(tabId);
    });

    // Live status updates - find tabs by ConnectionKey and update them
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::channelInfoUpdated,
            this, [this](const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount) {
        Q_UNUSED(profileImageUrl)

        // Find and update any tabs with matching ConnectionKey
        for (int tabId : m_tabBar->tabIds()) {
            ConnectionKey tabKey = m_tabBar->connectionKeyForTab(tabId);
            if (tabKey == key) {
                Channel channel = m_tabBar->channelForTab(tabId);
                channel.setLive(isLive);
                channel.setViewerCount(viewerCount);
                m_tabBar->updateTab(tabId, channel);
            }
        }
    });
}

void TabChatWidget::addTab(int tabId, const Channel& channel)
{
    m_tabBar->addTab(tabId, channel);
}

void TabChatWidget::removeTab(int tabId)
{
    m_trees.remove(tabId);
    m_tabBar->removeTab(tabId);
    if (m_tabBar->count() == 0) m_splitContainer->setCurrentTab(-1);  // Nothing else replaces its view
}

void TabChatWidget::updateTab(int tabId, const Channel& channel)
{
    m_tabBar->updateTab(tabId, channel);
}

void TabChatWidget::setTabSplitTree(int tabId, const SplitTree& tree)
{
    m_trees[tabId] = tree;
    updateAccountColors(tabId);

    QList<ChannelKey> channels;
    for (const auto& leafId : tree.allLeaves()) {
        const auto& key = tree.node(leafId)->connectionKey;
        if (key.isLive()) channels.append(ChannelKey(key.platform, key.channelId));
    }
    m_tabBar->setTabChannels(tabId, channels);

    auto node = tree.node(tree.rootId());
    while (node && !node->isLeaf()) node = tree.node(node->childA);
    m_tabBar->setTabConnectionKey(tabId, node ? node->connectionKey : ConnectionKey());
}

void TabChatWidget::updateAccountColors(int tabId)
{
    QHash<int, QColor> colorOf;
    for (const auto& account : AccountManager::instance()->getAllAccounts()) colorOf[account.id] = account.color;

    QList<QColor> colors;
    const SplitTree& tree = m_trees[tabId];
    for (const auto& leafId : tree.allLeaves()) {
        const auto* leaf = tree.node(leafId);
        colors.append(leaf->contentType == PaneContentType::Chat
            ? colorOf.value(leaf->connectionKey.accountId) : QColor());
    }
    m_tabBar->setTabAccountColors(tabId, colors);
}

void TabChatWidget::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    if (message.messageType() == MessageType::System || m_mentions->isOwn(message)) return;

    for (auto it = m_trees.cbegin(); it != m_trees.cend(); ++it) {
        if (it.key() == currentTabId()) continue;
        for (const auto& leafId : it->allLeaves()) {
            const auto* leaf = it->node(leafId);
            if (leaf->contentType != PaneContentType::Chat || leaf->connectionKey != key) continue;
            m_tabBar->addTabActivity(it.key(),
                m_mentions->isMention(message) ? TabActivity::Mention : TabActivity::Messages);
            break;
        }
    }
}

void TabChatWidget::setTabName(int tabId, const QString& name)
{
    m_tabBar->setTabName(tabId, name);
}

void TabChatWidget::setAutoTabName(int tabId, const QStringList& channelNames, int maxLength)
{
    m_tabBar->setAutoTabName(tabId, channelNames, maxLength);
}

void TabChatWidget::setTabFavorite(int tabId, bool favorite)
{
    m_tabBar->setTabFavorite(tabId, favorite);
}

void TabChatWidget::updateConnectionState(int tabId, ConnectionState state)
{
    m_tabBar->updateConnectionState(tabId, state);
}

void TabChatWidget::moveTab(int tabId, int newPosition)
{
    m_tabBar->moveTab(tabId, newPosition);
}

int TabChatWidget::tabCount() const
{
    return m_tabBar->count();
}

void TabChatWidget::setCurrentTab(int tabId)
{
    m_tabBar->setCurrentTab(tabId);
    m_splitContainer->setCurrentTab(tabId);
}

int TabChatWidget::currentTabId() const
{
    return m_tabBar->currentTabId();
}

QStringList TabChatWidget::paneChannelNames() const
{
    return m_splitContainer->paneChannelNames();
}

QByteArray TabChatWidget::saveSplitState() const
{
    // Serialize current split tree
    // TODO: Implement proper serialization
    return QByteArray();
}

void TabChatWidget::restoreSplitState(const QByteArray& state)
{
    Q_UNUSED(state)
    // TODO: Implement proper deserialization
}

void TabChatWidget::onCurrentChanged(int tabId)
{
    m_splitContainer->setCurrentTab(tabId);
    emit currentTabChanged(tabId);
}

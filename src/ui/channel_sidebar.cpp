#include "core/network_urls.h"
#include "channel_sidebar.h"
#include "elided_label.h"
#include "core/logging.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "database/channel_dao.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QIcon>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QScrollBar>


namespace {
constexpr int MIN_FULL_WIDTH = 240;  // Narrowest width that fits the filter buttons
}

ChannelSidebar::ChannelSidebar(QWidget* parent)
    : QWidget(parent)
    , m_networkManager(new QNetworkAccessManager(this))
    , m_streamStatusTimer(new QTimer(this))
{
    setupUi();

    // Update stream statuses every 60 seconds
    connect(m_streamStatusTimer, &QTimer::timeout, this, &ChannelSidebar::onStreamStatusUpdate);
    m_streamStatusTimer->start(60000);

    refreshAccounts();

    // Check stream status immediately on startup
    QTimer::singleShot(0, this, &ChannelSidebar::onStreamStatusUpdate);
}

void ChannelSidebar::initialize()
{
    // Connect to ChannelStore signals
    ChannelStore* store = ChannelStore::instance();
    connect(store, &ChannelStore::channelAdded, this, &ChannelSidebar::onChannelAdded);
    connect(store, &ChannelStore::channelRemoved, this, &ChannelSidebar::onChannelRemoved);
    connect(store, &ChannelStore::channelUpdated, this, &ChannelSidebar::onChannelUpdated);
    connect(store, &ChannelStore::channelKeyChanged, this, &ChannelSidebar::onChannelKeyChanged);
    connect(store, &ChannelStore::channelMoved, this, &ChannelSidebar::onChannelMoved);
    connect(store, &ChannelStore::liveStatusChanged, this, &ChannelSidebar::onLiveStatusChanged);

    // Load existing channels from store
    const auto& channels = store->channels();
    for (const auto& sidebarChannel : channels) {
        // Create channel model from sidebar channel data
        Channel channel(sidebarChannel.key.channelId, sidebarChannel.name,
                        sidebarChannel.displayName, sidebarChannel.key.platform);
        channel.setProfileImageUrl(sidebarChannel.profileImageUrl);
        channel.setLive(sidebarChannel.isLive);
        channel.setViewerCount(sidebarChannel.viewerCount);
        channel.setFavorite(sidebarChannel.isFavorite);

        // Create tile for this channel
        ChannelTileWidget* tile = new ChannelTileWidget(sidebarChannel.key, channel, QColor(), m_channelContainer);
        connect(tile, &ChannelTileWidget::clicked, this, &ChannelSidebar::onChannelClicked);
        connect(tile, &ChannelTileWidget::clickedLegacy, this, &ChannelSidebar::onChannelClickedLegacy);
        connect(tile, &ChannelTileWidget::favoriteClicked, this, [this](const ChannelKey& key, bool favorite) {
            ChannelStore::instance()->setFavorite(key, favorite);
        });
        connect(tile, &ChannelTileWidget::openPlayerClicked, this, [this](const ChannelKey& key) {
            emit openPlayerRequested(key);
        });
        connect(tile, &ChannelTileWidget::accountAvatarClicked, this, [this](const ChannelKey& key, int accountId) {
            emit openChannelRequested(key, accountId);
        });
        connect(tile, &ChannelTileWidget::removeRequested, this, [this](const ChannelKey& key) {
            emit removeChannelRequested(key);
        });
        connect(tile, &ChannelTileWidget::droppedOutside, this, &ChannelSidebar::channelDroppedOutside);

        // Set open accounts from store
        tile->updateOpenAccounts(sidebarChannel.openAccountIds, sidebarChannel.hiddenAccountIds);

        m_channelLayout->insertWidget(m_channelLayout->count() - 1, tile);
        m_channelTiles[sidebarChannel.key] = tile;
    }

    updateFilterCounts();
    applyFilter();
}

void ChannelSidebar::setupUi()
{
    setMinimumWidth(MIN_FULL_WIDTH);
    setMaximumWidth(400);
    setStyleSheet("background-color: #18181b;");

    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(0);

    // Channels header
    QWidget* channelsHeader = new QWidget(this);
    channelsHeader->setFixedHeight(32);
    channelsHeader->setStyleSheet("background: transparent;");
    QHBoxLayout* channelsHeaderLayout = new QHBoxLayout(channelsHeader);
    channelsHeaderLayout->setContentsMargins(16, 8, 16, 4);

    m_channelsLabel = new QLabel("CHANNELS", channelsHeader);
    m_channelsLabel->setStyleSheet("color: #71717a; font-size: 11px; font-weight: bold; letter-spacing: 1px; background: transparent; border: none;");
    channelsHeaderLayout->addWidget(m_channelsLabel);
    channelsHeaderLayout->addStretch();

    m_collapseButton = new QPushButton(channelsHeader);
    m_collapseButton->setIcon(QIcon(":/icons/chevron-left.svg"));
    m_collapseButton->setIconSize(QSize(16, 16));
    m_collapseButton->setFixedSize(24, 24);
    m_collapseButton->setCursor(Qt::PointingHandCursor);
    m_collapseButton->setToolTip("Collapse sidebar");
    m_collapseButton->setStyleSheet(
        "QPushButton { background: transparent; border: none; border-radius: 4px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
    );
    channelsHeaderLayout->addWidget(m_collapseButton);
    connect(m_collapseButton, &QPushButton::clicked, this, [this]() {
        if (m_state == SidebarState::Full)
            setState(SidebarState::IconsOnly);
        else if (m_state == SidebarState::IconsOnly)
            setState(SidebarState::Collapsed);
    });

    m_mainLayout->addWidget(channelsHeader);

    // Filter panel
    m_filterWidget = new QWidget(this);
    m_filterWidget->setStyleSheet("background-color: rgba(31, 31, 35, 0.5); border-bottom: 1px solid #2f2f35;");
    QVBoxLayout* filterLayout = new QVBoxLayout(m_filterWidget);
    filterLayout->setContentsMargins(12, 12, 12, 12);
    filterLayout->setSpacing(8);

    // Search bar
    m_searchEdit = new QLineEdit(m_filterWidget);
    m_searchEdit->setPlaceholderText("Search channels...");
    m_searchEdit->setStyleSheet(
        "QLineEdit { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 6px; "
        "padding: 6px 10px; color: #efeff1; font-size: 12px; }"
        "QLineEdit:focus { border: 1px solid #9147ff; }"
        "QLineEdit::placeholder { color: #71717a; }"
    );
    connect(m_searchEdit, &QLineEdit::textChanged, this, &ChannelSidebar::onSearchTextChanged);
    filterLayout->addWidget(m_searchEdit);

    // Filter buttons row
    QHBoxLayout* filterButtonsLayout = new QHBoxLayout();
    filterButtonsLayout->setSpacing(4);

    auto createFilterButton = [this](const QString& text) {
        QPushButton* btn = new QPushButton(text, m_filterWidget);
        btn->setCheckable(true);
        btn->setStyleSheet(
            "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
            "border-radius: 12px; padding: 4px 6px; font-size: 11px; }"
            "QPushButton:hover { background-color: #3f3f46; }"
            "QPushButton:checked { background-color: rgba(145, 71, 255, 0.2); color: #a78bfa; border-color: #9147ff; }"
        );
        return btn;
    };

    m_filterAll = createFilterButton("All 0");
    m_filterAll->setChecked(true);
    m_filterLive = createFilterButton("Live 0");
    m_filterLive->setStyleSheet(
        "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
        "border-radius: 12px; padding: 4px 6px; font-size: 11px; }"
        "QPushButton:hover { background-color: #3f3f46; }"
        "QPushButton:checked { background-color: rgba(239, 68, 68, 0.2); color: #ef4444; border-color: #ef4444; }"
    );
    m_filterOffline = createFilterButton("Offline 0");
    m_filterFavorites = createFilterButton("★ 0");
    m_filterFavorites->setStyleSheet(
        "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
        "border-radius: 12px; padding: 4px 6px; font-size: 11px; }"
        "QPushButton:hover { background-color: #3f3f46; }"
        "QPushButton:checked { background-color: rgba(251, 191, 36, 0.2); color: #fbbf24; border-color: #fbbf24; }"
    );

    connect(m_filterAll, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::All); });
    connect(m_filterLive, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Live); });
    connect(m_filterOffline, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Offline); });
    connect(m_filterFavorites, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Favorites); });

    filterButtonsLayout->addWidget(m_filterAll);
    filterButtonsLayout->addWidget(m_filterLive);
    filterButtonsLayout->addWidget(m_filterOffline);
    filterButtonsLayout->addWidget(m_filterFavorites);
    filterButtonsLayout->addStretch();

    filterLayout->addLayout(filterButtonsLayout);
    m_mainLayout->addWidget(m_filterWidget);

    // Create splitter for channels and accounts
    m_sidebarSplitter = new QSplitter(Qt::Vertical, this);
    m_sidebarSplitter->setStyleSheet(
        "QSplitter { background: transparent; }"
        "QSplitter::handle { background-color: #2f2f35; height: 4px; }"
        "QSplitter::handle:hover { background-color: #9147ff; }"
    );
    m_sidebarSplitter->setHandleWidth(4);

    // Top section: Channels
    QWidget* channelsSection = new QWidget();
    channelsSection->setStyleSheet("background: transparent;");
    QVBoxLayout* channelsSectionLayout = new QVBoxLayout(channelsSection);
    channelsSectionLayout->setContentsMargins(0, 0, 0, 0);
    channelsSectionLayout->setSpacing(0);

    // Channel scroll area
    m_channelScrollArea = new QScrollArea();
    m_channelScrollArea->setWidgetResizable(true);
    m_channelScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_channelScrollArea->setStyleSheet(
        "QScrollArea { border: none; background: transparent; }"
        "QScrollBar:vertical { background: #18181b; width: 8px; }"
        "QScrollBar::handle:vertical { background: #3f3f46; border-radius: 4px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    );

    m_channelContainer = new QWidget();
    m_channelContainer->setStyleSheet("background: transparent;");
    m_channelLayout = new QVBoxLayout(m_channelContainer);
    m_channelLayout->setContentsMargins(0, 8, 0, 8);
    m_channelLayout->setSpacing(2);
    m_channelLayout->addStretch();

    // Enable drag and drop
    setAcceptDrops(true);
    m_channelContainer->setAcceptDrops(true);
    m_channelScrollArea->setAcceptDrops(true);
    m_channelScrollArea->viewport()->setAcceptDrops(true);

    // Install event filter to handle drag events from scroll area
    m_channelContainer->installEventFilter(this);
    m_channelScrollArea->viewport()->installEventFilter(this);

    // Create drop indicator (hidden by default)
    m_dropIndicator = new QWidget(m_channelContainer);
    m_dropIndicator->setFixedHeight(3);
    m_dropIndicator->setStyleSheet("background-color: #9147ff; border-radius: 1px;");
    m_dropIndicator->hide();

    m_channelScrollArea->setWidget(m_channelContainer);
    channelsSectionLayout->addWidget(m_channelScrollArea, 1);

    // Adjust icons-only width when scrollbar visibility changes
    connect(m_channelScrollArea->verticalScrollBar(), &QScrollBar::rangeChanged,
            this, [this]() { updateIconsOnlyWidth(); });

    // Add Channel button
    m_addButton = new QPushButton("+ Add Channel", channelsSection);
    m_addButton->setStyleSheet(
        "QPushButton { color: #9147ff; background: transparent; border: none; font-size: 12px; "
        "padding: 8px 16px; text-align: left; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.1); }"
    );
    connect(m_addButton, &QPushButton::clicked, this, &ChannelSidebar::addChannelClicked);
    channelsSectionLayout->addWidget(m_addButton);

    m_sidebarSplitter->addWidget(channelsSection);

    // Bottom section: Accounts
    m_accountsWidget = new QWidget();
    m_accountsWidget->setStyleSheet("background-color: transparent;");
    QVBoxLayout* accountsMainLayout = new QVBoxLayout(m_accountsWidget);
    accountsMainLayout->setContentsMargins(0, 0, 0, 0);
    accountsMainLayout->setSpacing(0);

    // Accounts header
    QWidget* accountsHeader = new QWidget();
    accountsHeader->setFixedHeight(32);
    accountsHeader->setStyleSheet("background: transparent;");
    QHBoxLayout* accountsHeaderLayout = new QHBoxLayout(accountsHeader);
    accountsHeaderLayout->setContentsMargins(16, 8, 16, 4);

    m_accountsLabel = new QLabel("ACCOUNTS", accountsHeader);
    m_accountsLabel->setStyleSheet("color: #71717a; font-size: 11px; font-weight: bold; letter-spacing: 1px; background: transparent; border: none;");
    accountsHeaderLayout->addWidget(m_accountsLabel);
    accountsHeaderLayout->addStretch();

    accountsMainLayout->addWidget(accountsHeader);

    // Accounts scroll area
    QScrollArea* accountsScrollArea = new QScrollArea();
    accountsScrollArea->setWidgetResizable(true);
    accountsScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    accountsScrollArea->setStyleSheet(
        "QScrollArea { border: none; background: transparent; }"
        "QScrollBar:vertical { background: #18181b; width: 8px; }"
        "QScrollBar::handle:vertical { background: #3f3f46; border-radius: 4px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    );

    m_accountsContainer = new QWidget();
    m_accountsContainer->setStyleSheet("background: transparent;");
    m_accountsLayout = new QVBoxLayout(m_accountsContainer);
    m_accountsLayout->setContentsMargins(8, 0, 8, 8);
    m_accountsLayout->setSpacing(2);
    m_accountsLayout->addStretch();

    accountsScrollArea->setWidget(m_accountsContainer);
    accountsMainLayout->addWidget(accountsScrollArea, 1);

    // Add Account button
    m_addAccountButton = new QPushButton("+ Add Account", m_accountsWidget);
    m_addAccountButton->setStyleSheet(
        "QPushButton { color: #9147ff; background: transparent; border: none; font-size: 12px; "
        "padding: 8px 16px; text-align: left; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.1); }"
    );
    connect(m_addAccountButton, &QPushButton::clicked, this, &ChannelSidebar::addAccountClicked);
    accountsMainLayout->addWidget(m_addAccountButton);

    m_sidebarSplitter->addWidget(m_accountsWidget);

    // Restore splitter state or set default sizes
    QByteArray splitterState = SettingsManager::instance()->sidebarSplitterState();
    if (!splitterState.isEmpty()) {
        m_sidebarSplitter->restoreState(splitterState);
    } else {
        m_sidebarSplitter->setSizes({400, 150});
    }

    m_mainLayout->addWidget(m_sidebarSplitter, 1);

    // Footer with settings button
    m_footerWidget = new QWidget(this);
    m_footerWidget->setFixedHeight(48);
    m_footerWidget->setStyleSheet("background-color: #1f1f23; border-top: 1px solid #2f2f35;");
    QHBoxLayout* footerLayout = new QHBoxLayout(m_footerWidget);
    footerLayout->setContentsMargins(12, 0, 12, 0);

    m_settingsButton = new QPushButton("⚙  Settings", m_footerWidget);
    m_settingsButton->setStyleSheet(
        "QPushButton { color: #a1a1aa; background: transparent; border: 1px solid #3f3f46; font-size: 13px; padding: 10px; text-align: center; border-radius: 6px; }"
        "QPushButton:hover { color: #efeff1; background-color: #2f2f35; border-color: #52525b; }"
    );
    m_settingsButton->setToolTip("Open Settings");
    m_settingsButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_settingsButton, &QPushButton::clicked, this, &ChannelSidebar::settingsClicked);

    footerLayout->addWidget(m_settingsButton);

    m_mainLayout->addWidget(m_footerWidget);

    // Icons-only footer (shown only in IconsOnly state)
    m_iconsOnlyFooter = new QWidget(this);
    m_iconsOnlyFooter->setStyleSheet("background-color: #1f1f23; border-top: 1px solid #2f2f35;");
    auto* iconsFooterLayout = new QVBoxLayout(m_iconsOnlyFooter);
    iconsFooterLayout->setContentsMargins(4, 4, 4, 4);
    iconsFooterLayout->setSpacing(4);

    QString compactBtnStyle =
        "QPushButton { background: transparent; border: none; border-radius: 4px; "
        "color: #a1a1aa; font-size: 16px; padding: 4px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); color: #efeff1; }";

    auto* addBtnCompact = new QPushButton("+", m_iconsOnlyFooter);
    addBtnCompact->setFixedSize(36, 36);
    addBtnCompact->setCursor(Qt::PointingHandCursor);
    addBtnCompact->setToolTip("Add Channel");
    addBtnCompact->setStyleSheet(compactBtnStyle);
    connect(addBtnCompact, &QPushButton::clicked, this, &ChannelSidebar::addChannelClicked);
    iconsFooterLayout->addWidget(addBtnCompact, 0, Qt::AlignHCenter);

    auto* settingsBtnCompact = new QPushButton(QString::fromUtf8("\u2699"), m_iconsOnlyFooter);
    settingsBtnCompact->setFixedSize(36, 36);
    settingsBtnCompact->setCursor(Qt::PointingHandCursor);
    settingsBtnCompact->setToolTip("Settings");
    settingsBtnCompact->setStyleSheet(compactBtnStyle);
    connect(settingsBtnCompact, &QPushButton::clicked, this, &ChannelSidebar::settingsClicked);
    iconsFooterLayout->addWidget(settingsBtnCompact, 0, Qt::AlignHCenter);

    m_iconsOnlyFooter->hide();
    m_mainLayout->addWidget(m_iconsOnlyFooter);
}

void ChannelSidebar::addChannel(int dbId, const Channel& channel, const QColor& accountColor)
{
    ChannelKey key(channel.platform(), channel.id());

    // Check if we already have a tile for this channel
    if (m_channelTiles.contains(key)) {
        // Update existing tile
        m_channelTiles[key]->setChannel(channel);
        m_channelTiles[key]->setDbId(dbId);
        m_dbIdToKey[dbId] = key;
        return;
    }

    ChannelTileWidget* tile = new ChannelTileWidget(key, channel, accountColor, m_channelContainer);
    tile->setDbId(dbId);
    connect(tile, &ChannelTileWidget::clicked, this, &ChannelSidebar::onChannelClicked);
    connect(tile, &ChannelTileWidget::clickedLegacy, this, &ChannelSidebar::onChannelClickedLegacy);
    connect(tile, &ChannelTileWidget::favoriteClicked, this, [this](const ChannelKey& key, bool favorite) {
        // Find the dbId for this key and emit signal
        for (auto it = m_dbIdToKey.begin(); it != m_dbIdToKey.end(); ++it) {
            if (it.value() == key) {
                emit favoriteToggled(it.key(), favorite);
                break;
            }
        }
    });
    connect(tile, &ChannelTileWidget::openPlayerClicked, this, [this](const ChannelKey& key) {
        // Find the dbId for this key and emit signal
        for (auto it = m_dbIdToKey.begin(); it != m_dbIdToKey.end(); ++it) {
            if (it.value() == key) {
                qCDebug(lcUI) << "[Player] ChannelSidebar received openPlayerClicked for tab" << it.key();
                break;
            }
        }
        emit openPlayerRequested(key);
    });
    connect(tile, &ChannelTileWidget::accountAvatarClicked, this, [this](const ChannelKey& key, int accountId) {
        emit openChannelRequested(key, accountId);
    });
    connect(tile, &ChannelTileWidget::removeRequested, this, [this](const ChannelKey& key) {
        emit removeChannelRequested(key);
    });
    connect(tile, &ChannelTileWidget::droppedOutside, this, &ChannelSidebar::channelDroppedOutside);

    // Insert before the stretch
    m_channelLayout->insertWidget(m_channelLayout->count() - 1, tile);
    m_channelTiles[key] = tile;
    m_dbIdToKey[dbId] = key;

    if (m_state == SidebarState::IconsOnly)
        tile->setIconsOnly(true);

    // Update filter counts and apply filter
    updateFilterCounts();
    applyFilter();

    // Trigger stream status update
    QTimer::singleShot(500, this, &ChannelSidebar::onStreamStatusUpdate);
}

void ChannelSidebar::updateChannel(int dbId, const Channel& channel)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey[dbId];
        if (m_channelTiles.contains(key)) {
            m_channelTiles[key]->setChannel(channel);
        }
    }
}

void ChannelSidebar::removeChannel(int dbId)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey.take(dbId);
        if (m_channelTiles.contains(key)) {
            ChannelTileWidget* tile = m_channelTiles.take(key);
            m_channelLayout->removeWidget(tile);
            tile->deleteLater();
            updateFilterCounts();
        }
    }
}

void ChannelSidebar::clearTabMapping(int dbId)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey.take(dbId);
        if (m_channelTiles.contains(key)) {
            m_channelTiles[key]->setDbId(-1);
        }
    }
}


void ChannelSidebar::setActiveChannel(const ChannelKey& key)
{
    // Deactivate current active channel
    if (m_activeChannelKey.isValid() && m_channelTiles.contains(m_activeChannelKey)) {
        m_channelTiles[m_activeChannelKey]->setActive(false);
    }

    m_activeChannelKey = key;

    // Activate new channel
    if (key.isValid() && m_channelTiles.contains(key)) {
        m_channelTiles[key]->setActive(true);
    }
}

void ChannelSidebar::setActiveChannel(int dbId)
{
    // Deactivate previous
    if (m_activeDbId >= 0 && m_dbIdToKey.contains(m_activeDbId)) {
        ChannelKey oldKey = m_dbIdToKey[m_activeDbId];
        if (m_channelTiles.contains(oldKey)) {
            m_channelTiles[oldKey]->setActive(false);
        }
    }

    m_activeDbId = dbId;

    // Activate new
    if (dbId >= 0 && m_dbIdToKey.contains(dbId)) {
        ChannelKey newKey = m_dbIdToKey[dbId];
        m_activeChannelKey = newKey;
        if (m_channelTiles.contains(newKey)) {
            m_channelTiles[newKey]->setActive(true);
        }
    }
}

void ChannelSidebar::updateConnectionState(const ChannelKey& key, ConnectionState state)
{
    if (m_channelTiles.contains(key)) {
        m_channelTiles[key]->setConnectionState(state);
    }
}

void ChannelSidebar::updateConnectionState(int dbId, ConnectionState state)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey[dbId];
        if (m_channelTiles.contains(key)) {
            m_channelTiles[key]->setConnectionState(state);
        }
    }
}

void ChannelSidebar::updateChannelInfo(int dbId, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey[dbId];
        if (m_channelTiles.contains(key)) {
            ChannelTileWidget* tile = m_channelTiles[key];

            // Update profile image if provided
            if (!profileImageUrl.isEmpty()) {
                tile->loadProfileImage(profileImageUrl);
            }

            // Update live status
            tile->setLiveStatus(isLive, viewerCount);

            // Update filter counts since live status may have changed
            updateFilterCounts();
            applyFilter();
        }
    }
}

void ChannelSidebar::refreshAccounts()
{
    // Clear existing account tiles
    for (AccountTileWidget* tile : m_accountTiles) {
        m_accountsLayout->removeWidget(tile);
        tile->deleteLater();
    }
    m_accountTiles.clear();

    // Add accounts for each platform (insert before the stretch)
    for (PlatformType platform : {PlatformType::Twitch, PlatformType::Kick}) {
        QList<AccountRecord> accounts = AccountManager::instance()->getAccountsForPlatform(platform);
        for (const AccountRecord& account : accounts) {
            QString platformName = (platform == PlatformType::Twitch) ? "Twitch" : "Kick";
            AccountTileWidget* tile = new AccountTileWidget(
                account.id,
                account.displayName,
                platformName,
                account.color,
                account.isActive,
                account.profileImageUrl,
                m_accountsContainer
            );
            connect(tile, &AccountTileWidget::defaultClicked, this, &ChannelSidebar::onDefaultAccountClicked);
            // Insert before the stretch (which is at the end)
            m_accountsLayout->insertWidget(m_accountsLayout->count() - 1, tile);
            m_accountTiles.append(tile);
        }
    }
}

void ChannelSidebar::onChannelClicked(const ChannelKey& key)
{
    // Find the dbId for this key and emit channelSelected
    for (auto it = m_dbIdToKey.begin(); it != m_dbIdToKey.end(); ++it) {
        if (it.value() == key) {
            emit channelSelected(it.key());
            return;
        }
    }
    // If no tab exists, open with the default account for this platform
    AccountRecord active = AccountManager::instance()->getActiveAccount(key.platform);
    emit openChannelRequested(key, active.id);
}

void ChannelSidebar::onChannelClickedLegacy(int dbId)
{
    emit channelSelected(dbId);
}

void ChannelSidebar::onDefaultAccountClicked(int accountId)
{
    // Find the platform for this account and update UI
    AccountRecord account = AccountManager::instance()->getAllAccounts().value(0); // temp
    for (const AccountRecord& acc : AccountManager::instance()->getAllAccounts()) {
        if (acc.id == accountId) {
            // Set this account as the default for its platform
            AccountManager::instance()->setActiveAccount(acc.platform, accountId);

            // Update all account tiles for this platform
            for (AccountTileWidget* tile : m_accountTiles) {
                // Check if this tile belongs to the same platform by looking up its account
                for (const AccountRecord& tileAcc : AccountManager::instance()->getAllAccounts()) {
                    if (tileAcc.id == tile->accountId() && tileAcc.platform == acc.platform) {
                        tile->setDefault(tileAcc.id == accountId);
                        break;
                    }
                }
            }

            emit defaultAccountChanged(accountId);
            break;
        }
    }
}

void ChannelSidebar::onStreamStatusUpdate()
{
    updateStreamStatuses();

    // Only fetch profile images once on initial load
    if (!m_initialProfileFetchDone) {
        m_initialProfileFetchDone = true;
        fetchMissingProfileImages();
    }
}

void ChannelSidebar::updateStreamStatuses()
{
    if (m_channelTiles.isEmpty()) return;

    // Collect channel names by platform
    QStringList twitchLogins;
    QStringList kickSlugs;

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelKey key = it.key();
        QString name = it.value()->channelName();
        if (name.isEmpty()) continue;

        if (key.platform == PlatformType::Twitch) {
            twitchLogins.append(name);
        } else if (key.platform == PlatformType::Kick) {
            kickSlugs.append(name);
        }
    }

    // Fetch Twitch streams
    if (!twitchLogins.isEmpty()) {
        QString urlStr = apiProxyBaseUrl() + "/twitch/streams?logins=" + twitchLogins.join(",");
        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch Twitch stream statuses:" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject root = doc.object();
            QJsonObject streams = root["streams"].toObject();

            // Update Twitch tiles
            for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
                ChannelKey key = it.key();
                if (key.platform != PlatformType::Twitch) continue;

                QString channelName = it.value()->channelName().toLower();
                bool isLive = false;
                int viewers = 0;
                QString gameName, streamTitle;

                if (streams.contains(channelName)) {
                    QJsonObject stream = streams[channelName].toObject();
                    viewers = stream["viewer_count"].toInt();
                    gameName = stream["game_name"].toString();
                    streamTitle = stream["title"].toString();
                    isLive = true;
                }
                // Update ChannelStore (persists to DB)
                ChannelStore::instance()->setLiveStatus(key, isLive, viewers, gameName, streamTitle);
                it.value()->setLiveStatus(isLive, viewers);

                // Emit liveStatusChanged with dbId if we have one
                for (auto tabIt = m_dbIdToKey.begin(); tabIt != m_dbIdToKey.end(); ++tabIt) {
                    if (tabIt.value() == key) {
                        emit liveStatusChanged(tabIt.key(), isLive, viewers);
                        break;
                    }
                }
            }

            updateFilterCounts();
            applyFilter();
        });
    }

    // Fetch Kick streams
    if (!kickSlugs.isEmpty()) {
        QString urlStr = apiProxyBaseUrl() + "/kick/streams?slugs=" + kickSlugs.join(",");
        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch Kick stream statuses:" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject root = doc.object();
            QJsonObject streams = root["streams"].toObject();

            // Update Kick tiles
            for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
                ChannelKey key = it.key();
                if (key.platform != PlatformType::Kick) continue;

                QString channelName = it.value()->channelName().toLower();
                bool isLive = false;
                int viewers = 0;
                QString gameName, streamTitle;

                if (streams.contains(channelName)) {
                    QJsonObject stream = streams[channelName].toObject();
                    viewers = stream["viewer_count"].toInt();
                    gameName = stream["game_name"].toString();
                    streamTitle = stream["title"].toString();
                    isLive = true;
                }
                // Update ChannelStore (persists to DB)
                ChannelStore::instance()->setLiveStatus(key, isLive, viewers, gameName, streamTitle);
                it.value()->setLiveStatus(isLive, viewers);

                // Emit liveStatusChanged with dbId if we have one
                for (auto tabIt = m_dbIdToKey.begin(); tabIt != m_dbIdToKey.end(); ++tabIt) {
                    if (tabIt.value() == key) {
                        emit liveStatusChanged(tabIt.key(), isLive, viewers);
                        break;
                    }
                }
            }

            updateFilterCounts();
            applyFilter();
        });
    }
}

void ChannelSidebar::fetchMissingProfileImages()
{
    if (m_channelTiles.isEmpty()) return;

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelKey key = it.key();
        ChannelTileWidget* tile = it.value();
        QString channelName = tile->channelName();
        if (channelName.isEmpty()) continue;

        // Skip if we're already fetching this one (use channelId as tracking key)
        if (m_pendingProfileImageRequests.contains(key.channelId)) {
            continue;
        }

        // TODO: Check if tile already has a profile image loaded
        // For now, just fetch all missing images

        m_pendingProfileImageRequests.insert(key.channelId);

        // Fetch user info from proxy based on platform
        QString urlStr;
        if (key.platform == PlatformType::Kick) {
            urlStr = apiProxyBaseUrl() + "/kick/users/" + channelName.toLower();
        } else {
            urlStr = apiProxyBaseUrl() + "/twitch/users/" + channelName.toLower();
        }

        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, key, channelName]() {
            reply->deleteLater();
            m_pendingProfileImageRequests.remove(key.channelId);

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch user info for" << channelName << ":" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject user = doc.object();

            if (user.contains("profile_image_url")) {
                QUrl profileUrl = QUrl(user["profile_image_url"].toString());

                // Update the tile directly
                if (m_channelTiles.contains(key)) {
                    m_channelTiles[key]->loadProfileImage(profileUrl);
                }

                // Update ChannelStore
                ChannelStore::instance()->setProfileImageUrl(key, profileUrl);
            }
        });
    }
}

QString ChannelSidebar::formatViewerCount(int count)
{
    if (count >= 1000000) {
        return QString("%1M").arg(count / 1000000.0, 0, 'f', 1);
    } else if (count >= 1000) {
        return QString("%1K").arg(count / 1000.0, 0, 'f', 1);
    }
    return QString::number(count);
}

void ChannelSidebar::setChannelFavorite(int dbId, bool favorite)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey[dbId];
        if (m_channelTiles.contains(key)) {
            m_channelTiles[key]->setFavorite(favorite);
            updateFilterCounts();
            applyFilter();
        }
    }
}

void ChannelSidebar::saveSplitterState()
{
    SettingsManager::instance()->setSidebarSplitterState(m_sidebarSplitter->saveState());
}

void ChannelSidebar::setState(SidebarState state)
{
    if (m_state == state) return;
    m_state = state;

    switch (state) {
    case SidebarState::Full:       enterFullState(); break;
    case SidebarState::IconsOnly:  enterIconsOnlyState(); break;
    case SidebarState::Collapsed:  enterCollapsedState(); break;
    }

    SettingsManager::instance()->setSidebarState(static_cast<int>(state));
    emit stateChanged(state);
}

void ChannelSidebar::enterFullState()
{
    setMinimumWidth(MIN_FULL_WIDTH);
    setMaximumWidth(400);

    // Show all sections
    m_channelsLabel->show();
    m_filterWidget->show();
    m_accountsWidget->show();
    m_footerWidget->show();
    m_addButton->show();
    m_iconsOnlyFooter->hide();

    // Restore tiles to full mode
    for (auto* tile : m_channelTiles)
        tile->setIconsOnly(false);

    m_collapseButton->setIcon(QIcon(":/icons/chevron-left.svg"));
    m_collapseButton->setToolTip("Collapse sidebar");
    show();

    // Force splitter to restore saved width and re-enable handle
    if (auto* splitter = qobject_cast<QSplitter*>(parentWidget())) {
        QList<int> sizes = splitter->sizes();
        if (sizes.size() >= 2) {
            int total = sizes[0] + sizes[1];
            splitter->setSizes({m_savedFullWidth, total - m_savedFullWidth});
        }
        if (auto* handle = splitter->handle(1)) {
            handle->setEnabled(true);
            handle->setCursor(Qt::SplitHCursor);
        }
    }
}

void ChannelSidebar::enterIconsOnlyState()
{
    m_savedFullWidth = width();

    // Hide non-essential sections
    m_channelsLabel->hide();
    m_filterWidget->hide();
    m_accountsWidget->hide();
    m_footerWidget->hide();
    m_addButton->hide();
    m_iconsOnlyFooter->show();

    // Switch tiles to icons-only
    for (auto* tile : m_channelTiles)
        tile->setIconsOnly(true);

    // Set initial width based on scrollbar, then lock splitter
    bool hasScrollbar = m_channelScrollArea->verticalScrollBar()->maximum() > 0;
    int w = hasScrollbar ? 56 : 48;
    setMinimumWidth(w);
    setMaximumWidth(w);

    if (auto* splitter = qobject_cast<QSplitter*>(parentWidget())) {
        QList<int> sizes = splitter->sizes();
        if (sizes.size() >= 2) {
            int total = sizes[0] + sizes[1];
            splitter->setSizes({w, total - w});
        }
    }

    // Disable splitter handle so sidebar is not resizable
    if (auto* splitter = qobject_cast<QSplitter*>(parentWidget())) {
        if (auto* handle = splitter->handle(1)) {
            handle->setEnabled(false);
            handle->setCursor(Qt::ArrowCursor);
        }
    }

    m_collapseButton->setIcon(QIcon(":/icons/chevron-left.svg"));
    m_collapseButton->setToolTip("Hide sidebar");
    show();
}

void ChannelSidebar::enterCollapsedState()
{
    hide();
}

void ChannelSidebar::updateIconsOnlyWidth()
{
    if (m_state != SidebarState::IconsOnly) return;

    bool hasScrollbar = m_channelScrollArea->verticalScrollBar()->maximum() > 0;
    int w = hasScrollbar ? 56 : 48;

    if (minimumWidth() == w) return;

    setMinimumWidth(w);
    setMaximumWidth(w);
    if (auto* splitter = qobject_cast<QSplitter*>(parentWidget())) {
        QList<int> sizes = splitter->sizes();
        if (sizes.size() >= 2) {
            int total = sizes[0] + sizes[1];
            splitter->setSizes({w, total - w});
        }
    }
}

void ChannelSidebar::updateAccountColor(int accountId, const QColor& color)
{
    // Update channel tiles that use this account
    ChatTabManager* tabManager = ChatTabManager::instance();
    for (int dbId : tabManager->tabOrder()) {
        const ChatTab* tab = tabManager->tab(dbId);
        if (tab && tab->accountId == accountId) {
            if (m_dbIdToKey.contains(dbId)) {
                ChannelKey key = m_dbIdToKey[dbId];
                if (m_channelTiles.contains(key)) {
                    m_channelTiles[key]->setAccountColor(color);
                }
            }
        }
    }

    // Refresh accounts section to update account tiles
    refreshAccounts();
}

void ChannelSidebar::updateChannelAccountColor(int dbId, const QColor& color)
{
    if (m_dbIdToKey.contains(dbId)) {
        ChannelKey key = m_dbIdToKey[dbId];
        if (m_channelTiles.contains(key)) {
            m_channelTiles[key]->setAccountColor(color);
        }
    }
}

void ChannelSidebar::onFilterChanged(ChannelFilter filter)
{
    m_currentFilter = filter;

    // Update button states
    m_filterAll->setChecked(filter == ChannelFilter::All);
    m_filterLive->setChecked(filter == ChannelFilter::Live);
    m_filterOffline->setChecked(filter == ChannelFilter::Offline);
    m_filterFavorites->setChecked(filter == ChannelFilter::Favorites);

    applyFilter();
}

void ChannelSidebar::onSearchTextChanged(const QString& text)
{
    m_searchText = text.toLower().trimmed();
    applyFilter();
}

void ChannelSidebar::applyFilter()
{
    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelTileWidget* tile = it.value();
        bool visible = true;

        // Apply status filter
        switch (m_currentFilter) {
            case ChannelFilter::Live:
                visible = tile->isLive();
                break;
            case ChannelFilter::Offline:
                visible = !tile->isLive();
                break;
            case ChannelFilter::Favorites:
                visible = tile->isFavorite();
                break;
            case ChannelFilter::All:
            default:
                visible = true;
                break;
        }

        // Apply search filter
        if (visible && !m_searchText.isEmpty()) {
            QString channelName = tile->channelName().toLower();
            visible = channelName.contains(m_searchText);
        }

        tile->setVisible(visible);
    }
}

// ChannelStore slot handlers
void ChannelSidebar::onChannelAdded(const ChannelKey& key)
{
    if (m_channelTiles.contains(key)) {
        return;  // Already have this channel
    }

    const SidebarChannel* sidebarChannel = ChannelStore::instance()->channel(key);
    if (!sidebarChannel) {
        return;
    }

    Channel channel(key.channelId, sidebarChannel->name,
                    sidebarChannel->displayName, key.platform);
    channel.setProfileImageUrl(sidebarChannel->profileImageUrl);
    channel.setLive(sidebarChannel->isLive);
    channel.setViewerCount(sidebarChannel->viewerCount);
    channel.setFavorite(sidebarChannel->isFavorite);

    ChannelTileWidget* tile = new ChannelTileWidget(key, channel, QColor(), m_channelContainer);
    connect(tile, &ChannelTileWidget::clicked, this, &ChannelSidebar::onChannelClicked);
    connect(tile, &ChannelTileWidget::clickedLegacy, this, &ChannelSidebar::onChannelClickedLegacy);
    connect(tile, &ChannelTileWidget::favoriteClicked, this, [this](const ChannelKey& key, bool favorite) {
        ChannelStore::instance()->setFavorite(key, favorite);
    });
    connect(tile, &ChannelTileWidget::openPlayerClicked, this, [this](const ChannelKey& key) {
        emit openPlayerRequested(key);
    });
    connect(tile, &ChannelTileWidget::accountAvatarClicked, this, [this](const ChannelKey& key, int accountId) {
        emit openChannelRequested(key, accountId);
    });
    connect(tile, &ChannelTileWidget::removeRequested, this, [this](const ChannelKey& key) {
        emit removeChannelRequested(key);
    });
    connect(tile, &ChannelTileWidget::droppedOutside, this, &ChannelSidebar::channelDroppedOutside);

    // Set open accounts from store
    tile->updateOpenAccounts(sidebarChannel->openAccountIds, sidebarChannel->hiddenAccountIds);

    m_channelLayout->insertWidget(m_channelLayout->count() - 1, tile);
    m_channelTiles[key] = tile;

    if (m_state == SidebarState::IconsOnly)
        tile->setIconsOnly(true);

    updateFilterCounts();
    applyFilter();
}

void ChannelSidebar::onChannelRemoved(const ChannelKey& key)
{
    if (!m_channelTiles.contains(key)) {
        return;
    }

    ChannelTileWidget* tile = m_channelTiles.take(key);
    m_channelLayout->removeWidget(tile);
    tile->deleteLater();

    // Remove from dbId mapping
    for (auto it = m_dbIdToKey.begin(); it != m_dbIdToKey.end(); ++it) {
        if (it.value() == key) {
            m_dbIdToKey.erase(it);
            break;
        }
    }

    updateFilterCounts();
}

void ChannelSidebar::onChannelUpdated(const ChannelKey& key)
{
    if (!m_channelTiles.contains(key)) {
        return;
    }

    const SidebarChannel* sidebarChannel = ChannelStore::instance()->channel(key);
    if (!sidebarChannel) {
        return;
    }

    ChannelTileWidget* tile = m_channelTiles[key];
    tile->setFavorite(sidebarChannel->isFavorite);
    tile->updateOpenAccounts(sidebarChannel->openAccountIds, sidebarChannel->hiddenAccountIds);
    if (!sidebarChannel->profileImageUrl.isEmpty()) {
        tile->loadProfileImage(sidebarChannel->profileImageUrl);
    }

    updateFilterCounts();
    applyFilter();
}

void ChannelSidebar::onChannelKeyChanged(const ChannelKey& oldKey, const ChannelKey& newKey)
{
    qDebug() << "[ChannelSidebar] onChannelKeyChanged:" << oldKey.channelId << "->" << newKey.channelId;

    if (!m_channelTiles.contains(oldKey)) {
        qDebug() << "[ChannelSidebar] onChannelKeyChanged: old key not found in tiles";
        return;
    }

    // Take the tile from old key and re-insert with new key
    ChannelTileWidget* tile = m_channelTiles.take(oldKey);
    tile->setKey(newKey);
    m_channelTiles[newKey] = tile;

    // Update dbId mapping
    for (auto it = m_dbIdToKey.begin(); it != m_dbIdToKey.end(); ++it) {
        if (it.value() == oldKey) {
            it.value() = newKey;
            break;
        }
    }

    qDebug() << "[ChannelSidebar] onChannelKeyChanged: tile re-keyed successfully";
}

void ChannelSidebar::onChannelMoved(int fromIndex, int toIndex)
{
    Q_UNUSED(fromIndex)
    Q_UNUSED(toIndex)

    // Reorder widgets in layout to match ChannelStore order
    const auto& channels = ChannelStore::instance()->channels();

    // Remove all tiles from layout (but keep the stretch at the end)
    for (ChannelTileWidget* tile : m_channelTiles.values()) {
        m_channelLayout->removeWidget(tile);
    }

    // Re-add in ChannelStore order (insert before the stretch which is at the end)
    for (const auto& sidebarChannel : channels) {
        if (m_channelTiles.contains(sidebarChannel.key)) {
            m_channelLayout->insertWidget(m_channelLayout->count() - 1, m_channelTiles[sidebarChannel.key]);
        }
    }
}

void ChannelSidebar::onLiveStatusChanged(const ChannelKey& key)
{
    if (!m_channelTiles.contains(key)) {
        return;
    }

    const SidebarChannel* sidebarChannel = ChannelStore::instance()->channel(key);
    if (!sidebarChannel) {
        return;
    }

    m_channelTiles[key]->setLiveStatus(sidebarChannel->isLive, sidebarChannel->viewerCount);
    updateFilterCounts();
    applyFilter();
}

void ChannelSidebar::updateFilterCounts()
{
    int total = 0, live = 0, offline = 0, favorites = 0;

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelTileWidget* tile = it.value();
        total++;
        if (tile->isLive()) {
            live++;
        } else {
            offline++;
        }
        if (tile->isFavorite()) {
            favorites++;
        }
    }

    m_filterAll->setText(QString("All %1").arg(total));
    m_filterLive->setText(QString("Live %1").arg(live));
    m_filterOffline->setText(QString("Offline %1").arg(offline));
    m_filterFavorites->setText(QString("★ %1").arg(favorites));
}

void ChannelSidebar::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-sidebar")) {
        // Sidebar tile reordering - extract ChannelKey
        QByteArray data = event->mimeData()->data("application/x-streamchat-sidebar");
        QDataStream stream(&data, QIODevice::ReadOnly);
        QString channelId;
        int platformInt;
        stream >> channelId >> platformInt;
        m_dragSourceKey = ChannelKey(static_cast<PlatformType>(platformInt), channelId);
        event->acceptProposedAction();
    } else if (event->mimeData()->hasFormat("application/x-streamchat-account")) {
        // Account drop - accept to allow dropping on channels
        event->acceptProposedAction();
    }
}

void ChannelSidebar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-sidebar")) {
        // Sidebar tile reordering
        QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
        int dropIndex = getDropIndex(containerPos);
        updateDropIndicator(dropIndex);
        event->acceptProposedAction();
    } else if (event->mimeData()->hasFormat("application/x-streamchat-account")) {
        // Highlight tile under cursor
        QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
        ChannelTileWidget* targetTile = getTileAtPosition(containerPos);

        // Reset previous highlight
        for (auto* tile : m_channelTiles) {
            tile->setStyleSheet("");
        }

        if (targetTile) {
            // Check platform match
            QByteArray data = event->mimeData()->data("application/x-streamchat-account");
            QDataStream stream(&data, QIODevice::ReadOnly);
            int accountId;
            int platformInt;
            stream >> accountId >> platformInt;
            PlatformType platform = static_cast<PlatformType>(platformInt);

            if (platform == targetTile->platform()) {
                targetTile->setStyleSheet("background-color: rgba(145, 71, 255, 0.2); border-radius: 4px;");
            }
        }
        event->acceptProposedAction();
    }
}

void ChannelSidebar::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event)
    m_dropIndicator->hide();
    m_dropIndex = -1;
    m_dragSourceKey = ChannelKey();  // Reset

    // Reset any tile highlights
    for (auto* tile : m_channelTiles) {
        tile->setStyleSheet("");
    }
}

void ChannelSidebar::dropEvent(QDropEvent* event)
{
    m_dropIndicator->hide();

    // Reset any tile highlights
    for (auto* tile : m_channelTiles) {
        tile->setStyleSheet("");
    }

    if (event->mimeData()->hasFormat("application/x-streamchat-sidebar")) {
        // Sidebar tile reordering (independent from tabs)
        QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
        int dropIndex = getDropIndex(containerPos);
        int sourceIndex = ChannelStore::instance()->indexOf(m_dragSourceKey);

        if (sourceIndex >= 0 && dropIndex >= 0 && sourceIndex != dropIndex) {
            // Adjust drop index if dropping after the source position
            if (dropIndex > sourceIndex) {
                dropIndex--;
            }
            ChannelStore::instance()->moveChannel(sourceIndex, dropIndex);
        }
    } else if (event->mimeData()->hasFormat("application/x-streamchat-account")) {
        // Account drop on channel
        QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
        ChannelTileWidget* targetTile = getTileAtPosition(containerPos);

        if (targetTile) {
            QByteArray data = event->mimeData()->data("application/x-streamchat-account");
            QDataStream stream(&data, QIODevice::ReadOnly);
            int accountId;
            int platformInt;
            stream >> accountId >> platformInt;
            PlatformType platform = static_cast<PlatformType>(platformInt);

            if (platform == targetTile->platform()) {
                emit openChannelRequested(targetTile->channelKey(), accountId);
            }
        }
    }

    m_dragSourceKey = ChannelKey();  // Reset
    m_dropIndex = -1;
    event->acceptProposedAction();
}

bool ChannelSidebar::eventFilter(QObject* obj, QEvent* event)
{
    // Forward drag events from scroll area viewport/container to this widget
    if (obj == m_channelScrollArea->viewport() || obj == m_channelContainer) {
        switch (event->type()) {
            case QEvent::DragEnter: {
                auto* e = static_cast<QDragEnterEvent*>(event);
                dragEnterEvent(e);
                return true;
            }
            case QEvent::DragMove: {
                auto* e = static_cast<QDragMoveEvent*>(event);
                // Map position to sidebar coordinates
                QPoint sidebarPos = mapFromGlobal(static_cast<QWidget*>(obj)->mapToGlobal(e->position().toPoint()));
                QDragMoveEvent mappedEvent(sidebarPos, e->dropAction(), e->mimeData(), e->buttons(), e->modifiers());
                dragMoveEvent(&mappedEvent);
                if (mappedEvent.isAccepted()) {
                    e->acceptProposedAction();
                }
                return true;
            }
            case QEvent::DragLeave: {
                auto* e = static_cast<QDragLeaveEvent*>(event);
                dragLeaveEvent(e);
                return true;
            }
            case QEvent::Drop: {
                auto* e = static_cast<QDropEvent*>(event);
                // Map position to sidebar coordinates
                QPoint sidebarPos = mapFromGlobal(static_cast<QWidget*>(obj)->mapToGlobal(e->position().toPoint()));
                QDropEvent mappedEvent(sidebarPos, e->dropAction(), e->mimeData(), e->buttons(), e->modifiers());
                dropEvent(&mappedEvent);
                if (mappedEvent.isAccepted()) {
                    e->acceptProposedAction();
                }
                return true;
            }
            default:
                break;
        }
    }
    return QWidget::eventFilter(obj, event);
}

int ChannelSidebar::getDropIndex(const QPoint& pos) const
{
    // Use ChannelStore ordering (independent from tabs)
    const auto& channels = ChannelStore::instance()->channels();

    // Only consider visible tiles for drop position
    int lastVisibleIndex = -1;
    for (int i = 0; i < channels.size(); ++i) {
        const ChannelKey& key = channels[i].key;
        if (!m_channelTiles.contains(key)) continue;
        ChannelTileWidget* tile = m_channelTiles[key];
        if (!tile->isVisible()) {
            continue;
        }

        QRect tileRect = tile->geometry();
        int tileMidY = tileRect.top() + tileRect.height() / 2;

        if (pos.y() < tileMidY) {
            return i;
        }
        lastVisibleIndex = i;
    }

    // Past all visible tiles - return position after the last visible one
    return (lastVisibleIndex >= 0) ? lastVisibleIndex + 1 : 0;
}

void ChannelSidebar::updateDropIndicator(int dropStoreIndex)
{
    if (dropStoreIndex == m_dropIndex) {
        return;
    }

    m_dropIndex = dropStoreIndex;

    // Use ChannelStore ordering (independent from tabs)
    const auto& channels = ChannelStore::instance()->channels();

    // Find the Y position for the drop indicator based on store index
    int yPos = 8; // Start after top margin

    for (int i = 0; i < channels.size(); ++i) {
        const ChannelKey& key = channels[i].key;
        if (!m_channelTiles.contains(key)) continue;
        ChannelTileWidget* tile = m_channelTiles[key];
        if (!tile->isVisible()) {
            continue;
        }

        if (i >= dropStoreIndex) {
            yPos = tile->geometry().top();
            break;
        }

        yPos = tile->geometry().bottom() + 2; // +2 for spacing
    }

    // Position and show the drop indicator
    m_dropIndicator->setGeometry(12, yPos - 2, m_channelContainer->width() - 24, 3);
    m_dropIndicator->raise();
    m_dropIndicator->show();
}

ChannelTileWidget* ChannelSidebar::getTileAtPosition(const QPoint& pos) const
{
    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelTileWidget* tile = it.value();
        if (tile->isVisible() && tile->geometry().contains(pos)) {
            return tile;
        }
    }
    return nullptr;
}

// ChannelTileWidget implementation

ChannelTileWidget::ChannelTileWidget(const ChannelKey& key, const Channel& channel,
                                      const QColor& accountColor, QWidget* parent)
    : QWidget(parent)
    , m_key(key)
    , m_channel(channel)
    , m_accountColor(accountColor)
{
    setFixedHeight(52);
    setCursor(Qt::PointingHandCursor);
    setProperty("channelName", channel.name());

    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 6, 8, 6);
    layout->setSpacing(10);

    // Avatar with live indicator
    QWidget* avatarContainer = new QWidget(this);
    avatarContainer->setFixedSize(36, 36);

    m_avatarLabel = new QLabel(avatarContainer);
    m_avatarLabel->setFixedSize(36, 36);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    QString platformBorderColor = (key.platform == PlatformType::Kick) ? "#53fc18" : "#9147ff";
    m_avatarLabel->setStyleSheet(
        QString("background-color: #3f3f46; border-radius: 18px; color: #efeff1; font-weight: bold; "
                "border: 2px solid %1;").arg(platformBorderColor)
    );
    QString initial = channel.displayName().isEmpty() ? "?" : channel.displayName().left(1).toUpper();
    m_avatarLabel->setText(initial);

    loadProfileImage(channel.profileImageUrl());

    m_liveIndicator = new QWidget(avatarContainer);
    m_liveIndicator->setFixedSize(8, 8);
    m_liveIndicator->move(28, 28);
    m_liveIndicator->setStyleSheet(
        "background-color: #ef4444; border-radius: 4px; border: 1px solid #18181b;"
    );
    m_liveIndicator->setVisible(false);

    layout->addWidget(avatarContainer);

    // Name, status, and account avatars
    QWidget* infoWidget = new QWidget(this);
    QVBoxLayout* infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(2);

    // Name row with account avatars inline
    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(6);

    m_nameLabel = new ElidedLabel(channel.displayName(), infoWidget);
    m_nameLabel->setStyleSheet("color: #efeff1; font-size: 13px; font-weight: 500; background: transparent;");
    nameRow->addWidget(m_nameLabel);

    // Account avatars container (inline with name)
    m_accountAvatarsWidget = new QWidget(infoWidget);
    m_accountAvatarsLayout = new QHBoxLayout(m_accountAvatarsWidget);
    m_accountAvatarsLayout->setContentsMargins(0, 0, 0, 0);
    m_accountAvatarsLayout->setSpacing(2);
    nameRow->addWidget(m_accountAvatarsWidget);

    nameRow->addStretch();
    infoLayout->addLayout(nameRow);

    // Account color underline (hidden by default)
    m_accountColorIndicator = new QWidget(infoWidget);
    m_accountColorIndicator->setFixedHeight(2);
    m_accountColorIndicator->setVisible(false);

    m_statusLabel = new QLabel("Offline", infoWidget);
    m_statusLabel->setStyleSheet("color: #71717a; font-size: 11px; background: transparent;");
    infoLayout->addWidget(m_statusLabel);

    layout->addWidget(infoWidget, 1);

    // Player button
    m_playerButton = new QPushButton(this);
    m_playerButton->setIcon(QIcon(":/icons/play.svg"));
    m_playerButton->setIconSize(QSize(12, 12));
    m_playerButton->setFixedSize(28, 28);
    m_playerButton->setCursor(Qt::PointingHandCursor);
    m_playerButton->setToolTip("Open in video player");
    m_playerButton->setStyleSheet(
        "QPushButton { background: rgba(145, 71, 255, 0.2); border: 1px solid #9147ff; border-radius: 4px; }"
        "QPushButton:hover { background: #9147ff; }"
    );
    connect(m_playerButton, &QPushButton::clicked, this, [this]() {
        emit openPlayerClicked(m_key);
    });
    m_playerButton->setFocusPolicy(Qt::NoFocus);
    m_playerButton->setVisible(false);
    layout->addWidget(m_playerButton);

    // Favorite button
    m_favoriteButton = new QPushButton(this);
    m_favoriteButton->setFixedSize(28, 28);
    m_favoriteButton->setCursor(Qt::PointingHandCursor);
    m_favoriteButton->setIcon(QIcon(":/icons/star-outline.svg"));
    m_favoriteButton->setIconSize(QSize(18, 18));
    m_favoriteButton->setStyleSheet(
        "QPushButton { background: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    connect(m_favoriteButton, &QPushButton::clicked, this, [this]() {
        m_isFavorite = !m_isFavorite;
        m_favoriteButton->setIcon(m_isFavorite ? QIcon(":/icons/star-filled.svg") : QIcon(":/icons/star-outline.svg"));
        emit favoriteClicked(m_key, m_isFavorite);
    });
    layout->addWidget(m_favoriteButton);

    setFavorite(channel.isFavorite());

    // Account avatars will be set up when updateOpenAccounts is called
}

void ChannelTileWidget::setChannel(const Channel& channel)
{
    // Check if profile image URL has changed
    QUrl newProfileUrl = channel.profileImageUrl();
    if (!newProfileUrl.isEmpty() && newProfileUrl != m_loadedProfileImageUrl) {
        loadProfileImage(newProfileUrl);
    }

    m_channel = channel;
    setProperty("channelName", channel.name());
    updateDisplay();
}

void ChannelTileWidget::setActive(bool active)
{
    m_isActive = active;
    update();
}

void ChannelTileWidget::setLiveStatus(bool isLive, int viewerCount)
{
    m_isLive = isLive;
    m_viewerCount = viewerCount;
    updateDisplay();
}

void ChannelTileWidget::setConnectionState(ConnectionState state)
{
    m_connectionState = state;
    updateDisplay();
}

void ChannelTileWidget::setFavorite(bool favorite)
{
    m_isFavorite = favorite;
    m_favoriteButton->setIcon(favorite ? QIcon(":/icons/star-filled.svg") : QIcon(":/icons/star-outline.svg"));
    m_favoriteButton->setStyleSheet(
        favorite
            ? "QPushButton { background: transparent; border: none; }"
            : "QPushButton { background: transparent; border: none; }"
              "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
}

void ChannelTileWidget::setIconsOnly(bool iconsOnly)
{
    m_iconsOnly = iconsOnly;
    if (iconsOnly) {
        m_nameLabel->hide();
        m_statusLabel->hide();
        m_favoriteButton->hide();
        if (m_playerButton) m_playerButton->hide();
        if (m_liveIndicator) m_liveIndicator->hide();
        m_accountAvatarsWidget->hide();
        if (m_accountColorIndicator) m_accountColorIndicator->hide();
        layout()->setContentsMargins(6, 6, 6, 6);
        setFixedWidth(48);
        setToolTip(m_channel.displayName());
    } else {
        m_nameLabel->show();
        m_statusLabel->show();
        m_favoriteButton->show();
        if (m_liveIndicator && m_isLive) m_liveIndicator->show();
        m_accountAvatarsWidget->show();
        if (m_accountColorIndicator) m_accountColorIndicator->show();
        layout()->setContentsMargins(12, 6, 8, 6);
        setMaximumWidth(QWIDGETSIZE_MAX);
        setMinimumWidth(0);
        setToolTip("");
        updateDisplay();
    }
    update();
}

void ChannelTileWidget::setAccountColor(const QColor& color)
{
    m_accountColor = color;
    if (m_accountColorIndicator) {
        if (color.isValid()) {
            m_accountColorIndicator->setStyleSheet(
                QString("background-color: %1;").arg(color.name())
            );
            m_accountColorIndicator->show();
        } else {
            m_accountColorIndicator->hide();
        }
    }
}

void ChannelTileWidget::updateDisplay()
{
    m_nameLabel->setText(m_channel.displayName());

    // Update live indicator and player button - only visible when live and not in icons-only mode
    if (m_isLive) {
        m_liveIndicator->setVisible(!m_iconsOnly);
        m_playerButton->setVisible(!m_iconsOnly);
        // Format viewer count
        QString viewerText;
        if (m_viewerCount >= 1000000) {
            viewerText = QString("%1M viewers").arg(m_viewerCount / 1000000.0, 0, 'f', 1);
        } else if (m_viewerCount >= 1000) {
            viewerText = QString("%1K viewers").arg(m_viewerCount / 1000.0, 0, 'f', 1);
        } else {
            viewerText = QString("%1 viewers").arg(m_viewerCount);
        }
        m_statusLabel->setText(viewerText);
        m_statusLabel->setStyleSheet("color: #ef4444; font-size: 11px;");
    } else {
        m_liveIndicator->setVisible(false);
        m_playerButton->setVisible(false);
        m_statusLabel->setText("Offline");
        m_statusLabel->setStyleSheet("color: #71717a; font-size: 11px;");
    }

    // Show connection state if connecting
    if (m_connectionState == ConnectionState::Connecting) {
        m_statusLabel->setText("Connecting...");
        m_statusLabel->setStyleSheet("color: #fbbf24; font-size: 11px;");
    }
}

void ChannelTileWidget::loadProfileImage(const QUrl& url)
{
    if (url.isEmpty() || url == m_loadedProfileImageUrl) {
        return;
    }

    m_loadedProfileImageUrl = url;

    QNetworkAccessManager* nam = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    QNetworkReply* reply = nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QPixmap pixmap;
            if (pixmap.loadFromData(data)) {
                // Create circular mask (32x32 to fit inside 2px border)
                int imgSize = 32;
                QPixmap rounded(imgSize, imgSize);
                rounded.fill(Qt::transparent);
                QPainter painter(&rounded);
                painter.setRenderHint(QPainter::Antialiasing);
                QPainterPath path;
                path.addEllipse(0, 0, imgSize, imgSize);
                painter.setClipPath(path);
                painter.drawPixmap(0, 0, pixmap.scaled(imgSize, imgSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                m_avatarLabel->setPixmap(rounded);
                m_avatarLabel->setText("");
            }
        }
    });
}

void ChannelTileWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Background
    if (m_isActive) {
        painter.fillRect(rect(), QColor(63, 63, 70, 100));
        painter.fillRect(QRect(0, 0, 3, height()), QColor(145, 71, 255));
    } else if (m_isHovered) {
        painter.fillRect(rect(), QColor(63, 63, 70, 50));
    }
}

void ChannelTileWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_clickPending = true;
    }
    QWidget::mousePressEvent(event);
}

void ChannelTileWidget::mouseReleaseEvent(QMouseEvent* event)
{
    // Open on release, so that starting a drag doesn't also open the channel
    if (event->button() == Qt::LeftButton && m_clickPending) {
        m_clickPending = false;
        if (rect().contains(event->pos())) {
            emit clicked(m_key);
            if (m_dbId >= 0) {
                emit clickedLegacy(m_dbId);
            }
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void ChannelTileWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    // The first click already opened the channel
    event->accept();
}

void ChannelTileWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Check if drag started on account badge - let AccountAvatarWidget handle
    for (AccountAvatarWidget* avatar : m_accountAvatars) {
        if (avatar->geometry().contains(m_dragStartPos)) {
            QWidget::mouseMoveEvent(event);
            return;
        }
    }

    m_clickPending = false;

    // Start drag operation - include both MIME types:
    // - sidebar MIME for reordering within sidebar
    // - pane MIME for creating tabs/splits
    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData();

    // Sidebar reordering MIME
    QByteArray sidebarData;
    QDataStream sidebarStream(&sidebarData, QIODevice::WriteOnly);
    sidebarStream << m_key.channelId << static_cast<int>(m_key.platform);
    mimeData->setData("application/x-streamchat-sidebar", sidebarData);

    // Pane MIME for tabs/splits
    QByteArray paneData;
    QDataStream paneStream(&paneData, QIODevice::WriteOnly);

    // Use active account for platform, or anonymous if none
    AccountRecord activeAccount = AccountManager::instance()->getActiveAccount(m_key.platform);
    int accountId = activeAccount.id > 0 ? activeAccount.id : 0;  // 0 = anonymous

    // Format: platform, channelId, accountId, channelName
    paneStream << static_cast<int>(m_key.platform)
               << m_key.channelId
               << accountId
               << m_channel.displayName();

    mimeData->setData("application/x-streamchat-pane", paneData);
    mimeData->setText(m_channel.displayName());

    drag->setMimeData(mimeData);

    // Create drag pixmap
    QPixmap pixmap(size());
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(63, 63, 70, 200));
    painter.setPen(QColor(145, 71, 255));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    painter.setPen(Qt::white);
    painter.drawText(rect(), Qt::AlignCenter, m_channel.displayName());
    painter.end();

    drag->setPixmap(pixmap);
    drag->setHotSpot(event->pos());

    Qt::DropAction result = drag->exec(Qt::CopyAction);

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
            emit droppedOutside(m_key, accountId, m_channel.displayName(), globalPos);
        }
    }
}

void ChannelTileWidget::enterEvent(QEnterEvent* event)
{
    m_isHovered = true;
    update();
    QWidget::enterEvent(event);
}

void ChannelTileWidget::leaveEvent(QEvent* event)
{
    m_isHovered = false;
    update();
    QWidget::leaveEvent(event);
}

void ChannelTileWidget::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);

    QAction* openPlayerAction = menu.addAction("Open in Video Player");
    openPlayerAction->setIcon(QIcon::fromTheme("media-playback-start"));

    menu.addSeparator();

    QAction* favoriteAction = menu.addAction(m_isFavorite ? "Remove from Favorites" : "Add to Favorites");

    menu.addSeparator();

    QAction* removeAction = menu.addAction("Remove from Sidebar");
    removeAction->setIcon(QIcon::fromTheme("list-remove"));

    QAction* selected = menu.exec(event->globalPos());

    if (selected == openPlayerAction) {
        qCDebug(lcUI) << "[Player] Context menu: Open in Video Player for" << m_channel.name();
        emit openPlayerClicked(m_key);
    } else if (selected == favoriteAction) {
        m_isFavorite = !m_isFavorite;
        m_favoriteButton->setIcon(m_isFavorite ? QIcon(":/icons/star-filled.svg") : QIcon(":/icons/star-outline.svg"));
        emit favoriteClicked(m_key, m_isFavorite);
    } else if (selected == removeAction) {
        qDebug() << "[ChannelTile] Remove requested for key:" << m_key.channelId
                 << "platform:" << static_cast<int>(m_key.platform);
        emit removeRequested(m_key);
    }
}

void ChannelTileWidget::setupAccountAvatars()
{
    // Will be populated by updateOpenAccounts
}

void ChannelTileWidget::refreshAccounts()
{
    // Clear existing avatars
    for (AccountAvatarWidget* avatar : m_accountAvatars) {
        m_accountAvatarsLayout->removeWidget(avatar);
        avatar->deleteLater();
    }
    m_accountAvatars.clear();

    // Show avatars for accounts with open or hidden connections
    QSet<int> allAccountIds = m_openAccountIds | m_hiddenAccountIds;
    if (allAccountIds.isEmpty()) {
        return;
    }

    // Check if anonymous (accountId 0) has connection
    if (allAccountIds.contains(0)) {
        AccountAvatarWidget* anonAvatar = new AccountAvatarWidget(0, m_key, QUrl(), QColor(), true, m_accountAvatarsWidget);
        anonAvatar->setOpen(m_openAccountIds.contains(0));
        anonAvatar->setHidden(!m_openAccountIds.contains(0) && m_hiddenAccountIds.contains(0));
        connect(anonAvatar, &AccountAvatarWidget::clicked, this, [this](int accountId) {
            emit accountAvatarClicked(m_key, accountId);
        });
        m_accountAvatarsLayout->addWidget(anonAvatar);
        m_accountAvatars.append(anonAvatar);
    }

    // Add avatars for logged-in accounts with connections
    QList<AccountRecord> accounts = AccountManager::instance()->getAccountsForPlatform(m_key.platform);
    for (const AccountRecord& account : accounts) {
        if (allAccountIds.contains(account.id)) {
            AccountAvatarWidget* avatar = new AccountAvatarWidget(
                account.id, m_key, account.profileImageUrl, account.color, false, m_accountAvatarsWidget);
            avatar->setOpen(m_openAccountIds.contains(account.id));
            avatar->setHidden(!m_openAccountIds.contains(account.id) && m_hiddenAccountIds.contains(account.id));
            connect(avatar, &AccountAvatarWidget::clicked, this, [this](int accountId) {
                emit accountAvatarClicked(m_key, accountId);
            });
            m_accountAvatarsLayout->addWidget(avatar);
            m_accountAvatars.append(avatar);
        }
    }
}

void ChannelTileWidget::updateOpenAccounts(const QSet<int>& openAccountIds, const QSet<int>& hiddenAccountIds)
{
    m_openAccountIds = openAccountIds;
    m_hiddenAccountIds = hiddenAccountIds;
    refreshAccounts();
}

// AccountAvatarWidget implementation

AccountAvatarWidget::AccountAvatarWidget(int accountId, const ChannelKey& channelKey, const QUrl& profileImageUrl,
                                          const QColor& color, bool isAnonymous, QWidget* parent)
    : QWidget(parent)
    , m_accountId(accountId)
    , m_channelKey(channelKey)
    , m_color(color)
    , m_isAnonymous(isAnonymous)
{
    setFixedSize(18, 18);
    setCursor(Qt::PointingHandCursor);
    setToolTip(isAnonymous ? "Anonymous (no login)\nDrag to create tab" : "Click to open with this account\nDrag to create tab");

    // Load profile image if available
    if (!isAnonymous && profileImageUrl.isValid() && !profileImageUrl.isEmpty()) {
        QNetworkAccessManager* nam = new QNetworkAccessManager(this);
        QNetworkRequest request(profileImageUrl);
        QNetworkReply* reply = nam->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QPixmap pixmap;
                if (pixmap.loadFromData(reply->readAll())) {
                    m_profilePixmap = pixmap.scaled(16, 16, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                    update();
                }
            }
        });
    }
}

void AccountAvatarWidget::setOpen(bool open)
{
    m_isOpen = open;
    update();
}

void AccountAvatarWidget::setHidden(bool hidden)
{
    m_isHidden = hidden;
    update();
}

void AccountAvatarWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QRectF avatarRect(1, 1, 16, 16);

    if (m_isAnonymous) {
        // Draw incognito/anonymous icon
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(63, 63, 70));
        painter.drawEllipse(avatarRect);

        // Draw simple silhouette
        QPen pen(QColor(113, 113, 122), 1.5);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        // Head
        painter.drawEllipse(QRectF(6, 3, 6, 6));
        // Body
        painter.drawArc(QRectF(4, 9, 10, 8), 0, 180 * 16);
    } else if (!m_profilePixmap.isNull()) {
        // Draw profile image as circle
        QPainterPath path;
        path.addEllipse(avatarRect);
        painter.setClipPath(path);
        painter.drawPixmap(avatarRect.toRect(), m_profilePixmap);
        painter.setClipping(false);
    } else {
        // Draw colored circle
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_color.isValid() ? m_color : QColor(63, 63, 70));
        painter.drawEllipse(avatarRect);
    }

    // Draw state indicator
    if (m_isOpen) {
        // Visible tab: purple border ring
        QPen pen(QColor(145, 71, 255), 2);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(avatarRect.adjusted(-0.5, -0.5, 0.5, 0.5));
    } else if (m_isHidden) {
        // Hidden tab (logger active): purple dot at bottom-right
        painter.setPen(QPen(QColor(24, 24, 27), 1));
        painter.setBrush(QColor(145, 71, 255));
        painter.drawEllipse(QRectF(11, 11, 6, 6));
    } else if (m_isHovered) {
        QPen pen(QColor(82, 82, 91), 1.5);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(avatarRect);
    }
}

void AccountAvatarWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        event->accept();  // Keep the click from also opening the channel tile
        return;
    }
    QWidget::mousePressEvent(event);
}

void AccountAvatarWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Get channel info from ChannelStore
    const SidebarChannel* channel = ChannelStore::instance()->channel(m_channelKey);
    if (!channel) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Start drag operation with specific account
    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData();

    // Create pane MIME data: platform, channelId, accountId, channelName
    QByteArray channelData;
    QDataStream stream(&channelData, QIODevice::WriteOnly);
    stream << static_cast<int>(m_channelKey.platform)
           << m_channelKey.channelId
           << m_accountId
           << channel->displayName;

    mimeData->setData("application/x-streamchat-pane", channelData);
    mimeData->setText(channel->displayName);

    drag->setMimeData(mimeData);

    // Create drag pixmap - scale up for visibility
    QPixmap pixmap = grab().scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(12, 12));

    drag->exec(Qt::CopyAction);
}

void AccountAvatarWidget::mouseReleaseEvent(QMouseEvent* event)
{
    // Only emit click if not dragged
    if (event->button() == Qt::LeftButton) {
        if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
            emit clicked(m_accountId);
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void AccountAvatarWidget::enterEvent(QEnterEvent* event)
{
    m_isHovered = true;
    update();
    QWidget::enterEvent(event);
}

void AccountAvatarWidget::leaveEvent(QEvent* event)
{
    m_isHovered = false;
    update();
    QWidget::leaveEvent(event);
}

// AccountTileWidget implementation

AccountTileWidget::AccountTileWidget(int accountId, const QString& username, const QString& platform,
                                      const QColor& accountColor, bool isDefault,
                                      const QUrl& profileImageUrl, QWidget* parent)
    : QWidget(parent)
    , m_accountId(accountId)
    , m_platformType(platform == "Twitch" ? PlatformType::Twitch : PlatformType::Kick)
    , m_isDefault(isDefault)
{
    setFixedHeight(44);
    setStyleSheet("background: transparent; border: none;");
    setCursor(Qt::OpenHandCursor);  // Indicate draggable

    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(8);

    // Avatar (with profile image support)
    m_avatarLabel = new QLabel(this);
    m_avatarLabel->setFixedSize(28, 28);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    m_avatarLabel->setStyleSheet(
        "background-color: #3f3f46; border-radius: 14px; color: #efeff1; font-weight: bold; font-size: 11px; border: none;"
    );
    m_avatarLabel->setScaledContents(true);
    m_avatarLabel->setText(username.left(1).toUpper());

    // Load profile image if available
    if (profileImageUrl.isValid() && !profileImageUrl.isEmpty()) {
        QNetworkAccessManager* nam = new QNetworkAccessManager(this);
        QNetworkRequest request(profileImageUrl);
        QNetworkReply* reply = nam->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QPixmap pixmap;
                if (pixmap.loadFromData(reply->readAll())) {
                    // Create circular mask
                    QPixmap rounded(28, 28);
                    rounded.fill(Qt::transparent);
                    QPainter painter(&rounded);
                    painter.setRenderHint(QPainter::Antialiasing);
                    QPainterPath path;
                    path.addEllipse(0, 0, 28, 28);
                    painter.setClipPath(path);
                    painter.drawPixmap(0, 0, pixmap.scaled(28, 28, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                    m_avatarLabel->setPixmap(rounded);
                    m_avatarLabel->setText("");
                }
            }
        });
    }
    layout->addWidget(m_avatarLabel);

    // Name and platform
    QWidget* infoWidget = new QWidget(this);
    infoWidget->setStyleSheet("background: transparent; border: none;");
    QVBoxLayout* infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(1);

    // Name with color underline
    QWidget* nameContainer = new QWidget(infoWidget);
    nameContainer->setStyleSheet("background: transparent;");
    QVBoxLayout* nameContainerLayout = new QVBoxLayout(nameContainer);
    nameContainerLayout->setContentsMargins(0, 0, 0, 0);
    nameContainerLayout->setSpacing(1);

    m_nameLabel = new ElidedLabel(username, nameContainer);
    m_nameLabel->setStyleSheet("color: #efeff1; font-size: 12px; background: transparent; border: none;");
    nameContainerLayout->addWidget(m_nameLabel);

    // Account color underline under the name
    QWidget* colorUnderline = new QWidget(nameContainer);
    colorUnderline->setFixedHeight(2);
    if (accountColor.isValid()) {
        colorUnderline->setStyleSheet(
            QString("background-color: %1;").arg(accountColor.name())
        );
    } else {
        colorUnderline->setVisible(false);
    }
    nameContainerLayout->addWidget(colorUnderline);

    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(0);
    nameRow->addWidget(nameContainer);
    nameRow->addStretch();

    infoLayout->addLayout(nameRow);

    m_platformLabel = new QLabel(platform, infoWidget);
    m_platformLabel->setStyleSheet("color: #71717a; font-size: 10px; background: transparent; border: none;");
    infoLayout->addWidget(m_platformLabel);

    layout->addWidget(infoWidget, 1);

    // Default checkbox
    m_defaultCheckbox = new DefaultAccountCheckbox(isDefault, this);
    connect(m_defaultCheckbox, &DefaultAccountCheckbox::clicked, this, [this]() {
        if (!m_isDefault) {
            emit defaultClicked(m_accountId);
        }
    });
    layout->addWidget(m_defaultCheckbox);
}

void AccountTileWidget::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    m_defaultCheckbox->setDefault(isDefault);
}

void AccountTileWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        setCursor(Qt::ClosedHandCursor);
    }
    QWidget::mousePressEvent(event);
}

void AccountTileWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        return;
    }

    // Start drag operation
    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData();

    // Store account info in mime data
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << m_accountId << static_cast<int>(m_platformType);
    mimeData->setData("application/x-streamchat-account", data);

    drag->setMimeData(mimeData);
    drag->setPixmap(m_avatarLabel->grab());
    drag->setHotSpot(QPoint(14, 14));  // Center of avatar

    setCursor(Qt::OpenHandCursor);
    drag->exec(Qt::CopyAction);
}

// DefaultAccountCheckbox implementation

DefaultAccountCheckbox::DefaultAccountCheckbox(bool isDefault, QWidget* parent)
    : QWidget(parent)
    , m_isDefault(isDefault)
{
    setFixedSize(22, 22);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
}

void DefaultAccountCheckbox::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    setCursor(isDefault ? Qt::ArrowCursor : Qt::PointingHandCursor);
    update();
}

void DefaultAccountCheckbox::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QRect rect = this->rect();
    int size = qMin(rect.width(), rect.height());
    QRectF circle((rect.width() - size) / 2.0, (rect.height() - size) / 2.0, size, size);

    if (m_isDefault) {
        // Filled purple circle with gradient
        QLinearGradient gradient(circle.topLeft(), circle.bottomRight());
        gradient.setColorAt(0, QColor("#a855f7"));
        gradient.setColorAt(1, QColor("#7c3aed"));
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(circle.adjusted(1, 1, -1, -1));

        // Draw elegant checkmark
        QPen checkPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(checkPen);

        qreal cx = rect.center().x();
        qreal cy = rect.center().y() + 2;

        QPainterPath checkPath;
        checkPath.moveTo(cx - 4, cy);
        checkPath.lineTo(cx - 1, cy + 3);
        checkPath.lineTo(cx + 5, cy - 4);
        painter.drawPath(checkPath);
    } else {
        // Empty circle with border
        QColor borderColor = m_hovered ? QColor("#9147ff") : QColor("#52525b");
        painter.setPen(QPen(borderColor, 1.5));
        painter.setBrush(m_hovered ? QColor(145, 71, 255, 30) : Qt::transparent);
        painter.drawEllipse(circle.adjusted(2, 2, -2, -2));
    }
}

void DefaultAccountCheckbox::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !m_isDefault) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}

void DefaultAccountCheckbox::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void DefaultAccountCheckbox::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}

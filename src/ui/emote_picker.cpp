#include "emote_picker.h"
#include "add_account_dialog.h"
#include "app_menu.h"
#include "emote_grid_widget.h"
#include "kick_session_dialog.h"
#include "emotes/emote_cache.h"
#include "emotes/twemoji.h"
#include "database/emote_usage_dao.h"
#include "services/settings_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QKeyEvent>
#include <QIcon>
#include <QLabel>
#include <QScrollBar>
#include <QTimer>
#include <QApplication>

EmotePicker::EmotePicker(QWidget* parent)
    : QWidget(parent)
    , m_usageDao(new EmoteUsageDao(this))
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setFixedSize(380, 400);

    setupUi();
    setupTabs();
}

void EmotePicker::setupUi()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Container with styling
    QWidget* container = new QWidget(this);
    container->setObjectName("emotePickerContainer");
    container->setStyleSheet(R"(
        #emotePickerContainer {
            background-color: #18181b;
            border: 1px solid #3d3d3d;
            border-radius: 8px;
        }
    )");

    QVBoxLayout* containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(8, 8, 8, 8);
    containerLayout->setSpacing(8);

    // Search bar with close button
    QHBoxLayout* searchLayout = new QHBoxLayout();
    searchLayout->setSpacing(8);

    m_searchInput = new QLineEdit(this);
    m_searchInput->setPlaceholderText("Search emotes...");
    m_searchInput->setClearButtonEnabled(true);
    m_searchInput->setStyleSheet(R"(
        QLineEdit {
            background-color: #0e0e10;
            border: 1px solid #3d3d3d;
            border-radius: 4px;
            padding: 8px 12px;
            color: #efeff1;
            font-size: 13px;
        }
        QLineEdit:focus {
            border-color: #9147ff;
        }
    )");
    connect(m_searchInput, &QLineEdit::textChanged, this, &EmotePicker::onSearchTextChanged);

    QPushButton* closeButton = new QPushButton(this);
    closeButton->setIcon(QIcon(":/icons/close.svg"));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setFixedSize(28, 28);
    closeButton->setStyleSheet(R"(
        QPushButton {
            background-color: transparent;
            border: none;
            border-radius: 4px;
        }
        QPushButton:hover {
            background-color: rgba(255, 255, 255, 0.1);
        }
    )");
    connect(closeButton, &QPushButton::clicked, this, &QWidget::hide);

    searchLayout->addWidget(m_searchInput, 1);
    searchLayout->addWidget(closeButton);
    containerLayout->addLayout(searchLayout);

    // Tab bar
    m_tabBar = new IconTabBar(this);
    m_tabBar->setExpanding(false);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setElideMode(Qt::ElideNone);
    m_tabBar->setIconSize(QSize(16, 16));
    m_tabBar->setDocumentMode(true);
    m_tabBar->setStyleSheet(R"(
        QTabBar {
            background: transparent;
        }
        QTabBar::tab {
            background-color: transparent;
            color: #adadb8;
            padding: 6px 8px;
            margin-right: 1px;
            border: none;
            border-bottom: 2px solid transparent;
            font-size: 12px;
        }
        QTabBar::tab:selected {
            color: #efeff1;
            border-bottom-color: #9147ff;
        }
        QTabBar::tab:hover:!selected {
            color: #efeff1;
            background-color: rgba(255, 255, 255, 0.05);
        }
        QTabBar::scroller {
            width: 20px;
        }
        QTabBar QToolButton {
            background-color: #2a2a2a;
            border: none;
        }
        QTabBar QToolButton:hover {
            background-color: #3a3a3a;
        }
    )");
    connect(m_tabBar, &QTabBar::currentChanged, this, &EmotePicker::onTabChanged);
    containerLayout->addWidget(m_tabBar);

    // Scroll area with emote grid
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setStyleSheet(R"(
        QScrollArea {
            background-color: transparent;
            border: none;
        }
        QScrollBar:vertical {
            background-color: #0e0e10;
            width: 8px;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical {
            background-color: #3d3d3d;
            border-radius: 4px;
            min-height: 20px;
        }
        QScrollBar::handle:vertical:hover {
            background-color: #53535f;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0;
        }
    )");

    // Use EmoteGridWidget instead of FlowLayout
    m_gridWidget = new EmoteGridWidget(this);
    m_gridWidget->setEmoteSize(SettingsManager::instance()->emoteSizePixels());
    m_gridWidget->setStyleSheet("background-color: transparent;");
    m_scrollArea->setWidget(m_gridWidget);
    containerLayout->addWidget(m_scrollArea, 1);

    // Connect grid signals
    connect(m_gridWidget, &EmoteGridWidget::emoteClicked, this, &EmotePicker::onEmoteClicked);
    connect(m_gridWidget, &EmoteGridWidget::emoteDoubleClicked, this, &EmotePicker::onEmoteDoubleClicked);
    connect(m_gridWidget, &EmoteGridWidget::emoteHovered, this, &EmotePicker::onEmoteHovered);
    connect(m_gridWidget, &EmoteGridWidget::emoteContextMenu, this, &EmotePicker::onEmoteContextMenu);

    m_signInButton = new QPushButton(this);
    m_signInButton->setObjectName("emoteSignIn");
    m_signInButton->setCursor(Qt::PointingHandCursor);
    m_signInButton->setStyleSheet(R"(
        QPushButton {
            background-color: #2a1a40;
            border: 1px solid #9147ff;
            border-radius: 4px;
            padding: 6px;
            color: #efeff1;
            font-size: 12px;
            font-weight: normal;
        }
        QPushButton:hover { background-color: #3b2360; }
    )");
    m_signInButton->hide();
    connect(m_signInButton, &QPushButton::clicked, this, &EmotePicker::signInAgain);
    containerLayout->addWidget(m_signInButton);

    connect(emoteCache(), &EmoteCache::accountEmotesChanged, this, [this](int accountId) {
        if (accountId == m_accountId && isVisible()) refreshEmotes();
    });

    // Status bar
    m_statusLabel = new QLabel(this);
    m_statusLabel->setStyleSheet(R"(
        QLabel {
            color: #adadb8;
            font-size: 12px;
            padding: 4px 0;
        }
    )");
    m_statusLabel->setFixedHeight(24);
    containerLayout->addWidget(m_statusLabel);

    mainLayout->addWidget(container);

    // Install event filter for keyboard navigation
    m_searchInput->installEventFilter(this);
}

int EmotePicker::addIconTab(const QString& iconPath, const QString& tooltip)
{
    int index = m_tabBar->addTab(QIcon(iconPath), QString());
    m_tabBar->setTabToolTip(index, tooltip);
    m_tabBar->setIconTab(index);
    return index;
}

void EmotePicker::setupTabs()
{
    // Clear existing tabs
    while (m_tabBar->count() > 0) {
        m_tabBar->removeTab(0);
    }
    m_visibleTabs.clear();
    m_tabIndexMap.clear();

    // Always show frequent and favorites
    int tabIndex = 0;

    tabIndex = addIconTab(":/icons/clock.svg", "Recent & Most Used");
    m_tabIndexMap[Tab::Frequent] = tabIndex;
    m_visibleTabs.append(Tab::Frequent);

    tabIndex = addIconTab(":/icons/star-outline.svg", "Favorites");
    m_tabIndexMap[Tab::Favorites] = tabIndex;
    m_visibleTabs.append(Tab::Favorites);

    // Provider tabs
    tabIndex = m_tabBar->addTab("7TV");
    m_tabBar->setTabToolTip(tabIndex, "7TV Emotes");
    m_tabIndexMap[Tab::SevenTV] = tabIndex;
    m_visibleTabs.append(Tab::SevenTV);

    tabIndex = m_tabBar->addTab("BTTV");
    m_tabBar->setTabToolTip(tabIndex, "BetterTTV Emotes");
    m_tabIndexMap[Tab::BetterTTV] = tabIndex;
    m_visibleTabs.append(Tab::BetterTTV);

    tabIndex = m_tabBar->addTab("FFZ");
    m_tabBar->setTabToolTip(tabIndex, "FrankerFaceZ Emotes");
    m_tabIndexMap[Tab::FrankerFaceZ] = tabIndex;
    m_visibleTabs.append(Tab::FrankerFaceZ);

    // Platform-specific tab (Twitch or Kick)
    if (m_platform == PlatformType::Kick) {
        tabIndex = m_tabBar->addTab("Kick");
        m_tabBar->setTabToolTip(tabIndex, "Kick Emotes");
        m_tabIndexMap[Tab::Kick] = tabIndex;
        m_visibleTabs.append(Tab::Kick);
    } else {
        tabIndex = m_tabBar->addTab("Twitch");
        m_tabBar->setTabToolTip(tabIndex, "Twitch Emotes");
        m_tabIndexMap[Tab::Twitch] = tabIndex;
        m_visibleTabs.append(Tab::Twitch);
    }

    tabIndex = addIconTab(":/icons/smile.svg", "Emoji");
    m_tabIndexMap[Tab::Emoji] = tabIndex;
    m_visibleTabs.append(Tab::Emoji);
}

void EmotePicker::setChannelId(const QString& channelId)
{
    if (m_channelId != channelId) {
        m_channelId = channelId;
        refreshEmotes();
    }
}

void EmotePicker::setPlatform(PlatformType platform)
{
    if (m_platform != platform) {
        m_platform = platform;
        setupTabs();  // Rebuild tabs for new platform
    }
}

void EmotePicker::setAccountId(int accountId)
{
    if (m_accountId != accountId) {
        m_accountId = accountId;
        refreshEmotes();
    }
}

EmoteCache* EmotePicker::emoteCache() const
{
    return EmoteCache::instance();
}

void EmotePicker::refreshEmotes()
{
    if (m_isSearching) {
        onSearchTextChanged(m_searchInput->text());
    } else {
        onTabChanged(m_tabBar->currentIndex());
    }
}

void EmotePicker::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_searchInput->clear();
    m_searchInput->setFocus();
    m_isSearching = false;
    emoteCache()->refreshAccountEmotes(m_accountId, m_channelId);

    // Update emote size from settings
    m_gridWidget->setEmoteSize(SettingsManager::instance()->emoteSizePixels());

    // Default to frequent tab
    m_tabBar->setCurrentIndex(m_tabIndexMap[Tab::Frequent]);
    populateFrequent();
}

void EmotePicker::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool EmotePicker::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == m_searchInput && event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Tab) {
            // Cycle through tabs
            int next = (m_tabBar->currentIndex() + 1) % m_tabBar->count();
            m_tabBar->setCurrentIndex(next);
            return true;
        }
    }

    return QWidget::eventFilter(obj, event);
}

void EmotePicker::onSearchTextChanged(const QString& text)
{
    m_isSearching = !text.isEmpty();
    if (m_isSearching) {
        m_signInButton->hide();
        populateSearchResults(text);
    } else {
        onTabChanged(m_tabBar->currentIndex());
    }
}

void EmotePicker::onTabChanged(int index)
{
    if (m_isSearching) return;
    if (index < 0 || index >= m_visibleTabs.size()) return;

    Tab tab = m_visibleTabs[index];
    populateGrid(tab);
}

void EmotePicker::populateGrid(Tab tab)
{
    m_signInButton->setText(m_platform == PlatformType::Kick
        ? "Log in to kick.com to load all your subscriber emotes" : "Sign in to Twitch again to load your subscriber emotes");
    m_signInButton->setVisible((tab == Tab::Twitch || tab == Tab::Kick) && emoteCache()->accountNeedsSignIn(m_accountId));
    switch (tab) {
        case Tab::Frequent:
            populateFrequent();
            break;
        case Tab::Favorites:
            populateFavorites();
            break;
        case Tab::SevenTV:
            populateProvider(EmoteProvider::SevenTV);
            break;
        case Tab::BetterTTV:
            populateProvider(EmoteProvider::BetterTTV);
            break;
        case Tab::FrankerFaceZ:
            populateProvider(EmoteProvider::FrankerFaceZ);
            break;
        case Tab::Twitch:
            populateProvider(EmoteProvider::Twitch);
            break;
        case Tab::Kick:
            populateProvider(EmoteProvider::Kick);
            break;
        case Tab::Emoji:
            populateEmoji();
            break;
    }
}

void EmotePicker::populateSearchResults(const QString& query)
{
    QList<Emote> results = emoteCache()->searchEmotes(query, m_channelId, 100, m_accountId);
    m_gridWidget->setEmotes(results);
    updateStatusBar(QString("%1 results").arg(results.size()));
}

void EmotePicker::populateFrequent()
{
    QList<Emote> emotes;

    // Get most used emotes for this channel + account
    QList<EmoteUsage> mostUsed = m_usageDao->getMostUsed(m_channelId, m_accountId, 12);
    QSet<QString> mostUsedCodes;

    for (const EmoteUsage& usage : mostUsed) {
        Emote emote = emoteCache()->findEmote(usage.emoteCode, m_channelId, m_accountId);
        if (emote.isValid()) {
            emotes.append(emote);
            mostUsedCodes.insert(usage.emoteCode);
        }
    }

    // Get recent emotes (excluding those already in most used)
    QList<EmoteUsage> recent = m_usageDao->getRecent(m_channelId, m_accountId, 24);

    for (const EmoteUsage& usage : recent) {
        if (!mostUsedCodes.contains(usage.emoteCode)) {
            Emote emote = emoteCache()->findEmote(usage.emoteCode, m_channelId, m_accountId);
            if (emote.isValid()) {
                emotes.append(emote);
                if (emotes.size() >= 24) break;
            }
        }
    }

    m_gridWidget->setEmotes(emotes);

    if (emotes.isEmpty()) {
        updateStatusBar("Use some emotes to see them here");
    } else {
        updateStatusBar("");
    }
}

void EmotePicker::populateFavorites()
{
    QList<Emote> emotes;
    QList<EmoteFavorite> favorites = m_usageDao->getFavorites();

    for (const EmoteFavorite& fav : favorites) {
        Emote emote = emoteCache()->findEmote(fav.emoteCode, m_channelId, m_accountId);
        if (emote.isValid()) {
            emotes.append(emote);
        }
    }

    m_gridWidget->setEmotes(emotes);

    if (emotes.isEmpty()) {
        updateStatusBar("Right-click emotes to favorite them");
    } else {
        updateStatusBar(QString("%1 favorites").arg(emotes.size()));
    }
}

void EmotePicker::populateProvider(EmoteProvider provider)
{
    // Get channel and global emotes separately
    QList<Emote> channelEmotes;
    QList<Emote> globalEmotes;

    for (const Emote& emote : emoteCache()->getChannelEmotes(m_channelId)) {
        if (emote.provider() == provider && emoteCache()->mayUse(emote, m_channelId, m_accountId)) {
            (emoteCache()->isGlobalKickEmote(emote) ? globalEmotes : channelEmotes).append(emote);
        }
    }

    for (const Emote& emote : emoteCache()->getGlobalEmotes()) {
        if (emote.provider() == provider) {
            globalEmotes.append(emote);
        }
    }

    // Each emote appears once: with this channel, else with the account's
    // other channels, else as global
    QSet<QString> shown;
    for (const Emote& emote : channelEmotes + globalEmotes) shown.insert(emote.id());

    QList<EmoteSection> sections{{QString(), channelEmotes}};
    if (provider == EmoteProvider::Twitch || provider == EmoteProvider::Kick) {
        for (auto section : emoteCache()->accountEmotes(m_accountId)) {
            section.emotes.removeIf([&shown](const Emote& emote) { return shown.contains(emote.id()); });
            if (section.title.isEmpty()) section.title = "Other";
            sections.append(section);
        }
    }
    sections.append({"Global", globalEmotes});

    int total = 0;
    QList<EmoteSection> filled;
    for (const auto& section : sections) {
        if (section.emotes.isEmpty()) continue;
        total += section.emotes.size();
        filled.append(section);
    }
    if (filled.size() == 1 && !globalEmotes.isEmpty()) filled.first().title.clear();
    m_gridWidget->setSections(filled);
    updateStatusBar(QString("%1 emotes").arg(total));
}

void EmotePicker::signInAgain()
{
    hide();
    // The chat, and this picker with it, may be replaced while the dialog is open
    auto* owner = parentWidget()->window();
    QTimer::singleShot(0, owner, [owner, account = AccountDao().getAccountById(m_accountId)] {
        if (account.platform == PlatformType::Kick) KickSessionDialog(account.id, owner).exec();
        else AddAccountDialog(account, owner).exec();
    });
}

void EmotePicker::populateEmoji()
{
    // Common emoji organized by rough category
    // Format: emoji character, then we extract codepoints for Twemoji URL
    static const QStringList emojiList = {
        // Smileys & Emotion
        QString::fromUtf8("\xF0\x9F\x98\x80"), // 😀
        QString::fromUtf8("\xF0\x9F\x98\x83"), // 😃
        QString::fromUtf8("\xF0\x9F\x98\x84"), // 😄
        QString::fromUtf8("\xF0\x9F\x98\x81"), // 😁
        QString::fromUtf8("\xF0\x9F\x98\x86"), // 😆
        QString::fromUtf8("\xF0\x9F\x98\x85"), // 😅
        QString::fromUtf8("\xF0\x9F\xA4\xA3"), // 🤣
        QString::fromUtf8("\xF0\x9F\x98\x82"), // 😂
        QString::fromUtf8("\xF0\x9F\x99\x82"), // 🙂
        QString::fromUtf8("\xF0\x9F\x98\x89"), // 😉
        QString::fromUtf8("\xF0\x9F\x98\x8A"), // 😊
        QString::fromUtf8("\xF0\x9F\x98\x87"), // 😇
        QString::fromUtf8("\xF0\x9F\xA5\xB0"), // 🥰
        QString::fromUtf8("\xF0\x9F\x98\x8D"), // 😍
        QString::fromUtf8("\xF0\x9F\xA4\xA9"), // 🤩
        QString::fromUtf8("\xF0\x9F\x98\x98"), // 😘
        QString::fromUtf8("\xF0\x9F\x98\x9A"), // 😚
        QString::fromUtf8("\xF0\x9F\x98\x8B"), // 😋
        QString::fromUtf8("\xF0\x9F\x98\x9B"), // 😛
        QString::fromUtf8("\xF0\x9F\x98\x9C"), // 😜
        QString::fromUtf8("\xF0\x9F\xA4\xAA"), // 🤪
        QString::fromUtf8("\xF0\x9F\x98\x9D"), // 😝
        QString::fromUtf8("\xF0\x9F\xA4\x91"), // 🤑
        QString::fromUtf8("\xF0\x9F\xA4\x97"), // 🤗
        QString::fromUtf8("\xF0\x9F\xA4\xAD"), // 🤭
        QString::fromUtf8("\xF0\x9F\xA4\xAB"), // 🤫
        QString::fromUtf8("\xF0\x9F\xA4\x94"), // 🤔
        QString::fromUtf8("\xF0\x9F\x98\x90"), // 😐
        QString::fromUtf8("\xF0\x9F\x98\x91"), // 😑
        QString::fromUtf8("\xF0\x9F\x98\xB6"), // 😶
        QString::fromUtf8("\xF0\x9F\x98\x8F"), // 😏
        QString::fromUtf8("\xF0\x9F\x98\x92"), // 😒
        QString::fromUtf8("\xF0\x9F\x99\x84"), // 🙄
        QString::fromUtf8("\xF0\x9F\x98\xAC"), // 😬
        QString::fromUtf8("\xF0\x9F\x98\xAE\xE2\x80\x8D\xF0\x9F\x92\xA8"), // 😮‍💨
        QString::fromUtf8("\xF0\x9F\xA4\xA5"), // 🤥
        QString::fromUtf8("\xF0\x9F\x98\x8C"), // 😌
        QString::fromUtf8("\xF0\x9F\x98\x94"), // 😔
        QString::fromUtf8("\xF0\x9F\x98\xAA"), // 😪
        QString::fromUtf8("\xF0\x9F\xA4\xA4"), // 🤤
        QString::fromUtf8("\xF0\x9F\x98\xB4"), // 😴
        QString::fromUtf8("\xF0\x9F\x98\xB7"), // 😷
        QString::fromUtf8("\xF0\x9F\xA4\x92"), // 🤒
        QString::fromUtf8("\xF0\x9F\xA4\x95"), // 🤕
        QString::fromUtf8("\xF0\x9F\xA4\xA2"), // 🤢
        QString::fromUtf8("\xF0\x9F\xA4\xAE"), // 🤮
        QString::fromUtf8("\xF0\x9F\xA4\xA7"), // 🤧
        QString::fromUtf8("\xF0\x9F\xA5\xB5"), // 🥵
        QString::fromUtf8("\xF0\x9F\xA5\xB6"), // 🥶
        QString::fromUtf8("\xF0\x9F\xA5\xB4"), // 🥴
        QString::fromUtf8("\xF0\x9F\x98\xB5"), // 😵
        QString::fromUtf8("\xF0\x9F\xA4\xAF"), // 🤯
        QString::fromUtf8("\xF0\x9F\xA4\xA0"), // 🤠
        QString::fromUtf8("\xF0\x9F\xA5\xB3"), // 🥳
        QString::fromUtf8("\xF0\x9F\xA5\xB8"), // 🥸
        QString::fromUtf8("\xF0\x9F\x98\x8E"), // 😎
        QString::fromUtf8("\xF0\x9F\xA4\x93"), // 🤓
        QString::fromUtf8("\xF0\x9F\xA7\x90"), // 🧐
        QString::fromUtf8("\xF0\x9F\x98\x95"), // 😕
        QString::fromUtf8("\xF0\x9F\x98\x9F"), // 😟
        QString::fromUtf8("\xF0\x9F\x99\x81"), // 🙁
        QString::fromUtf8("\xF0\x9F\x98\xAE"), // 😮
        QString::fromUtf8("\xF0\x9F\x98\xAF"), // 😯
        QString::fromUtf8("\xF0\x9F\x98\xB2"), // 😲
        QString::fromUtf8("\xF0\x9F\x98\xB3"), // 😳
        QString::fromUtf8("\xF0\x9F\xA5\xBA"), // 🥺
        QString::fromUtf8("\xF0\x9F\x98\xA6"), // 😦
        QString::fromUtf8("\xF0\x9F\x98\xA7"), // 😧
        QString::fromUtf8("\xF0\x9F\x98\xA8"), // 😨
        QString::fromUtf8("\xF0\x9F\x98\xB0"), // 😰
        QString::fromUtf8("\xF0\x9F\x98\xA5"), // 😥
        QString::fromUtf8("\xF0\x9F\x98\xA2"), // 😢
        QString::fromUtf8("\xF0\x9F\x98\xAD"), // 😭
        QString::fromUtf8("\xF0\x9F\x98\xB1"), // 😱
        QString::fromUtf8("\xF0\x9F\x98\x96"), // 😖
        QString::fromUtf8("\xF0\x9F\x98\xA3"), // 😣
        QString::fromUtf8("\xF0\x9F\x98\x9E"), // 😞
        QString::fromUtf8("\xF0\x9F\x98\x93"), // 😓
        QString::fromUtf8("\xF0\x9F\x98\xA9"), // 😩
        QString::fromUtf8("\xF0\x9F\x98\xAB"), // 😫
        QString::fromUtf8("\xF0\x9F\xA5\xB1"), // 🥱
        QString::fromUtf8("\xF0\x9F\x98\xA4"), // 😤
        QString::fromUtf8("\xF0\x9F\x98\xA1"), // 😡
        QString::fromUtf8("\xF0\x9F\x98\xA0"), // 😠
        QString::fromUtf8("\xF0\x9F\xA4\xAC"), // 🤬
        QString::fromUtf8("\xF0\x9F\x98\x88"), // 😈
        QString::fromUtf8("\xF0\x9F\x91\xBF"), // 👿
        QString::fromUtf8("\xF0\x9F\x92\x80"), // 💀
        QString::fromUtf8("\xF0\x9F\x92\xA9"), // 💩
        QString::fromUtf8("\xF0\x9F\xA4\xA1"), // 🤡
        QString::fromUtf8("\xF0\x9F\x91\xB9"), // 👹
        QString::fromUtf8("\xF0\x9F\x91\xBA"), // 👺
        QString::fromUtf8("\xF0\x9F\x91\xBB"), // 👻
        QString::fromUtf8("\xF0\x9F\x91\xBD"), // 👽
        QString::fromUtf8("\xF0\x9F\x91\xBE"), // 👾
        QString::fromUtf8("\xF0\x9F\xA4\x96"), // 🤖
        // Gestures
        QString::fromUtf8("\xF0\x9F\x91\x8D"), // 👍
        QString::fromUtf8("\xF0\x9F\x91\x8E"), // 👎
        QString::fromUtf8("\xF0\x9F\x91\x8A"), // 👊
        QString::fromUtf8("\xE2\x9C\x8A"),     // ✊
        QString::fromUtf8("\xF0\x9F\xA4\x9B"), // 🤛
        QString::fromUtf8("\xF0\x9F\xA4\x9C"), // 🤜
        QString::fromUtf8("\xF0\x9F\x91\x8F"), // 👏
        QString::fromUtf8("\xF0\x9F\x99\x8C"), // 🙌
        QString::fromUtf8("\xF0\x9F\x91\x90"), // 👐
        QString::fromUtf8("\xF0\x9F\xA4\xB2"), // 🤲
        QString::fromUtf8("\xF0\x9F\xA4\x9D"), // 🤝
        QString::fromUtf8("\xF0\x9F\x99\x8F"), // 🙏
        QString::fromUtf8("\xE2\x9C\x8D"),     // ✍
        QString::fromUtf8("\xF0\x9F\x92\xAA"), // 💪
        QString::fromUtf8("\xF0\x9F\xA6\xBE"), // 🦾
        QString::fromUtf8("\xF0\x9F\x96\x95"), // 🖕
        QString::fromUtf8("\xE2\x9C\x8C"),     // ✌
        QString::fromUtf8("\xF0\x9F\xA4\x9E"), // 🤞
        QString::fromUtf8("\xF0\x9F\xA4\x9F"), // 🤟
        QString::fromUtf8("\xF0\x9F\xA4\x98"), // 🤘
        QString::fromUtf8("\xF0\x9F\x91\x8C"), // 👌
        QString::fromUtf8("\xF0\x9F\xA4\x8C"), // 🤌
        QString::fromUtf8("\xF0\x9F\xA4\x8F"), // 🤏
        QString::fromUtf8("\xF0\x9F\x91\x88"), // 👈
        QString::fromUtf8("\xF0\x9F\x91\x89"), // 👉
        QString::fromUtf8("\xF0\x9F\x91\x86"), // 👆
        QString::fromUtf8("\xF0\x9F\x91\x87"), // 👇
        QString::fromUtf8("\xE2\x98\x9D"),     // ☝
        QString::fromUtf8("\xE2\x9C\x8B"),     // ✋
        QString::fromUtf8("\xF0\x9F\xA4\x9A"), // 🤚
        QString::fromUtf8("\xF0\x9F\x96\x90"), // 🖐
        QString::fromUtf8("\xF0\x9F\x96\x96"), // 🖖
        QString::fromUtf8("\xF0\x9F\x91\x8B"), // 👋
        QString::fromUtf8("\xF0\x9F\xA4\x99"), // 🤙
        // Hearts & Love
        QString::fromUtf8("\xE2\x9D\xA4"),     // ❤
        QString::fromUtf8("\xF0\x9F\xA7\xA1"), // 🧡
        QString::fromUtf8("\xF0\x9F\x92\x9B"), // 💛
        QString::fromUtf8("\xF0\x9F\x92\x9A"), // 💚
        QString::fromUtf8("\xF0\x9F\x92\x99"), // 💙
        QString::fromUtf8("\xF0\x9F\x92\x9C"), // 💜
        QString::fromUtf8("\xF0\x9F\x96\xA4"), // 🖤
        QString::fromUtf8("\xF0\x9F\xA4\x8D"), // 🤍
        QString::fromUtf8("\xF0\x9F\xA4\x8E"), // 🤎
        QString::fromUtf8("\xF0\x9F\x92\x94"), // 💔
        QString::fromUtf8("\xF0\x9F\x92\x95"), // 💕
        QString::fromUtf8("\xF0\x9F\x92\x96"), // 💖
        QString::fromUtf8("\xF0\x9F\x92\x97"), // 💗
        QString::fromUtf8("\xF0\x9F\x92\x98"), // 💘
        QString::fromUtf8("\xF0\x9F\x92\x9D"), // 💝
        QString::fromUtf8("\xF0\x9F\x92\x9E"), // 💞
        QString::fromUtf8("\xF0\x9F\x92\x9F"), // 💟
        QString::fromUtf8("\xF0\x9F\x92\x8B"), // 💋
        QString::fromUtf8("\xF0\x9F\x92\xAF"), // 💯
        // Symbols
        QString::fromUtf8("\xF0\x9F\x94\xA5"), // 🔥
        QString::fromUtf8("\xE2\xAD\x90"),     // ⭐
        QString::fromUtf8("\xF0\x9F\x8C\x9F"), // 🌟
        QString::fromUtf8("\xE2\x9C\xA8"),     // ✨
        QString::fromUtf8("\xF0\x9F\x92\xAB"), // 💫
        QString::fromUtf8("\xF0\x9F\x92\xA5"), // 💥
        QString::fromUtf8("\xF0\x9F\x92\xA2"), // 💢
        QString::fromUtf8("\xF0\x9F\x92\xA6"), // 💦
        QString::fromUtf8("\xF0\x9F\x92\xA8"), // 💨
        QString::fromUtf8("\xF0\x9F\x92\xAC"), // 💬
        QString::fromUtf8("\xF0\x9F\x92\xAD"), // 💭
        QString::fromUtf8("\xF0\x9F\x92\xA4"), // 💤
        QString::fromUtf8("\xE2\x9C\x85"),     // ✅
        QString::fromUtf8("\xE2\x9D\x8C"),     // ❌
        QString::fromUtf8("\xE2\x9D\x93"),     // ❓
        QString::fromUtf8("\xE2\x9D\x97"),     // ❗
        QString::fromUtf8("\xE2\x9A\xA0"),     // ⚠
        QString::fromUtf8("\xF0\x9F\x9A\xAB"), // 🚫
        // Food & Drink
        QString::fromUtf8("\xF0\x9F\x8D\x95"), // 🍕
        QString::fromUtf8("\xF0\x9F\x8D\x94"), // 🍔
        QString::fromUtf8("\xF0\x9F\x8D\x9F"), // 🍟
        QString::fromUtf8("\xF0\x9F\x8C\xAD"), // 🌭
        QString::fromUtf8("\xF0\x9F\x8D\xBF"), // 🍿
        QString::fromUtf8("\xF0\x9F\x8D\xA9"), // 🍩
        QString::fromUtf8("\xF0\x9F\x8D\xAA"), // 🍪
        QString::fromUtf8("\xF0\x9F\x8D\xB0"), // 🍰
        QString::fromUtf8("\xF0\x9F\x8D\xBA"), // 🍺
        QString::fromUtf8("\xF0\x9F\x8D\xBB"), // 🍻
        QString::fromUtf8("\xF0\x9F\xA5\x82"), // 🥂
        QString::fromUtf8("\xE2\x98\x95"),     // ☕
        // Animals
        QString::fromUtf8("\xF0\x9F\x90\xB6"), // 🐶
        QString::fromUtf8("\xF0\x9F\x90\xB1"), // 🐱
        QString::fromUtf8("\xF0\x9F\x90\xAD"), // 🐭
        QString::fromUtf8("\xF0\x9F\x90\xB9"), // 🐹
        QString::fromUtf8("\xF0\x9F\x90\xB0"), // 🐰
        QString::fromUtf8("\xF0\x9F\xA6\x8A"), // 🦊
        QString::fromUtf8("\xF0\x9F\x90\xBB"), // 🐻
        QString::fromUtf8("\xF0\x9F\x90\xBC"), // 🐼
        QString::fromUtf8("\xF0\x9F\x90\xA8"), // 🐨
        QString::fromUtf8("\xF0\x9F\x90\xAF"), // 🐯
        QString::fromUtf8("\xF0\x9F\xA6\x81"), // 🦁
        QString::fromUtf8("\xF0\x9F\x90\xB7"), // 🐷
        QString::fromUtf8("\xF0\x9F\x90\xB8"), // 🐸
        QString::fromUtf8("\xF0\x9F\x90\xB5"), // 🐵
        QString::fromUtf8("\xF0\x9F\x99\x88"), // 🙈
        QString::fromUtf8("\xF0\x9F\x99\x89"), // 🙉
        QString::fromUtf8("\xF0\x9F\x99\x8A"), // 🙊
        QString::fromUtf8("\xF0\x9F\x90\x94"), // 🐔
        QString::fromUtf8("\xF0\x9F\xA6\x86"), // 🦆
        QString::fromUtf8("\xF0\x9F\xA6\x85"), // 🦅
        QString::fromUtf8("\xF0\x9F\xA6\x89"), // 🦉
        QString::fromUtf8("\xF0\x9F\x90\x8D"), // 🐍
        QString::fromUtf8("\xF0\x9F\x90\xA2"), // 🐢
        QString::fromUtf8("\xF0\x9F\x90\x99"), // 🐙
        QString::fromUtf8("\xF0\x9F\xA6\x91"), // 🦑
        QString::fromUtf8("\xF0\x9F\xA6\x90"), // 🦐
        QString::fromUtf8("\xF0\x9F\xA6\x80"), // 🦀
        QString::fromUtf8("\xF0\x9F\x90\x9D"), // 🐝
        QString::fromUtf8("\xF0\x9F\xA6\x8B"), // 🦋
    };

    QList<Emote> emotes;

    for (const QString& emoji : emojiList) {
        QList<EmojiMatch> matches = Twemoji::findEmoji(emoji);
        if (!matches.isEmpty()) {
            const EmojiMatch& match = matches.first();
            // Use codepoints as ID, emoji character as code
            Emote emote(match.codepoints, emoji, EmoteProvider::Emoji, match.url);
            emotes.append(emote);
        }
    }

    m_gridWidget->setEmotes(emotes);
    updateStatusBar(QString("%1 emoji").arg(emotes.size()));
}

void EmotePicker::updateStatusBar(const QString& text)
{
    m_statusLabel->setText(text);
}

void EmotePicker::onEmoteClicked(const Emote& emote)
{
    emit emoteSelected(emote.code());
}

void EmotePicker::onEmoteDoubleClicked(const Emote& emote)
{
    emit emoteDoubleClicked(emote.code());
    hide();
}

void EmotePicker::onEmoteHovered(const Emote& emote)
{
    QString providerName = emoteProviderToString(emote.provider()).toUpper();
    updateStatusBar(QString("%1 (%2)").arg(emote.code(), providerName));
}

void EmotePicker::onEmoteContextMenu(const Emote& emote, const QPoint& pos)
{
    AppMenu menu(this);

    bool isFav = m_usageDao->isFavorite(emote.code(), emote.provider());

    QAction* favAction;
    if (isFav) {
        favAction = menu.addAction("Remove from Favorites");
        connect(favAction, &QAction::triggered, this, [this, emote]() {
            m_usageDao->removeFavorite(emote.code(), emote.provider());
            emit favoriteToggled(emote, false);
            if (m_tabBar->currentIndex() == m_tabIndexMap[Tab::Favorites]) {
                populateFavorites();
            }
        });
    } else {
        favAction = menu.addAction("Add to Favorites");
        connect(favAction, &QAction::triggered, this, [this, emote]() {
            m_usageDao->addFavorite(emote.code(), emote.id(), emote.provider());
            emit favoriteToggled(emote, true);
        });
    }

    menu.exec(pos);
}

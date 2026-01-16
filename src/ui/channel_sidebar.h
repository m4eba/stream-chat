#ifndef CHANNEL_SIDEBAR_H
#define CHANNEL_SIDEBAR_H

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QLineEdit>
#include <QUrl>
#include <QSet>
#include <QNetworkAccessManager>
#include "core/models/channel.h"
#include "core/models/platform_type.h"
#include "core/models/connection_state.h"

class ChannelTileWidget;
class AccountTileWidget;

enum class ChannelFilter {
    All,
    Live,
    Offline,
    Favorites
};

class ChannelSidebar : public QWidget {
    Q_OBJECT

public:
    explicit ChannelSidebar(QWidget* parent = nullptr);

    void addChannel(int tabIndex, const Channel& channel, const QColor& accountColor = QColor());
    void updateChannel(int tabIndex, const Channel& channel);
    void removeChannel(int tabIndex);
    void moveChannel(int from, int to);
    void setActiveChannel(int tabIndex);
    void updateConnectionState(int tabIndex, ConnectionState state);
    void updateChannelInfo(int tabIndex, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void refreshAccounts();
    void setChannelFavorite(int tabIndex, bool favorite);
    void updateAccountColor(int accountId, const QColor& color);
    void updateChannelAccountColor(int tabIndex, const QColor& color);
    void saveSplitterState();

signals:
    void channelSelected(int tabIndex);
    void addChannelClicked();
    void addAccountClicked();
    void settingsClicked();
    void favoriteToggled(int tabIndex, bool favorite);
    void defaultAccountChanged(int accountId);
    void openPlayerRequested(int tabIndex);
    void channelMoved(int from, int to);
    void liveStatusChanged(int tabIndex, bool isLive, int viewerCount);

private slots:
    void onChannelClicked(int tabIndex);
    void onStreamStatusUpdate();
    void onFilterChanged(ChannelFilter filter);
    void onSearchTextChanged(const QString& text);
    void onDefaultAccountClicked(int accountId);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    void setupUi();
    void updateStreamStatuses();
    void fetchMissingProfileImages();
    void applyFilter();
    void updateFilterCounts();
    QString formatViewerCount(int count);
    int getDropIndex(const QPoint& pos) const;
    void updateDropIndicator(int index);

    QVBoxLayout* m_mainLayout;

    // Header
    QWidget* m_headerWidget;
    QLabel* m_titleLabel;

    // Filter panel
    QWidget* m_filterWidget;
    QLineEdit* m_searchEdit;
    QPushButton* m_filterAll;
    QPushButton* m_filterLive;
    QPushButton* m_filterOffline;
    QPushButton* m_filterFavorites;
    ChannelFilter m_currentFilter = ChannelFilter::All;
    QString m_searchText;

    // Channel list
    QScrollArea* m_channelScrollArea;
    QWidget* m_channelContainer;
    QVBoxLayout* m_channelLayout;

    // Accounts section
    QWidget* m_accountsWidget;
    QLabel* m_accountsLabel;
    QVBoxLayout* m_accountsLayout;
    QWidget* m_accountsContainer;
    QPushButton* m_addAccountButton;

    // Footer
    QWidget* m_footerWidget;
    QPushButton* m_addButton;
    QPushButton* m_settingsButton;

    QHash<int, ChannelTileWidget*> m_channelTiles;
    QList<AccountTileWidget*> m_accountTiles;
    int m_activeTabIndex = -1;

    // Drag and drop
    QWidget* m_dropIndicator = nullptr;
    int m_dropIndex = -1;
    int m_dragSourceIndex = -1;

    QSplitter* m_sidebarSplitter;
    QTimer* m_streamStatusTimer;
    QNetworkAccessManager* m_networkManager;
    QSet<int> m_pendingProfileImageRequests;
    bool m_initialProfileFetchDone = false;

    static const QString PROXY_URL;
};

// Channel tile widget
class ChannelTileWidget : public QWidget {
    Q_OBJECT

public:
    explicit ChannelTileWidget(int tabIndex, const Channel& channel,
                                const QColor& accountColor = QColor(), QWidget* parent = nullptr);

    void setChannel(const Channel& channel);
    void setActive(bool active);
    void setLiveStatus(bool isLive, int viewerCount = 0);
    void setConnectionState(ConnectionState state);
    void setFavorite(bool favorite);
    void setAccountColor(const QColor& color);
    void loadProfileImage(const QUrl& url);
    int tabIndex() const { return m_tabIndex; }
    void setTabIndex(int index) { m_tabIndex = index; }
    bool isLive() const { return m_isLive; }
    bool isFavorite() const { return m_isFavorite; }
    QString channelName() const { return m_channel.name(); }

signals:
    void clicked(int tabIndex);
    void favoriteClicked(int tabIndex, bool favorite);
    void openPlayerClicked(int tabIndex);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void updateDisplay();

    int m_tabIndex;
    Channel m_channel;
    QColor m_accountColor;
    bool m_isActive = false;
    bool m_isHovered = false;
    bool m_isLive = false;
    bool m_isFavorite = false;
    int m_viewerCount = 0;
    ConnectionState m_connectionState = ConnectionState::Disconnected;
    QUrl m_loadedProfileImageUrl;

    QLabel* m_avatarLabel;
    QWidget* m_liveIndicator;
    QLabel* m_nameLabel;
    QLabel* m_statusLabel;
    QLabel* m_favoriteLabel;
    QPushButton* m_favoriteButton;
    QPushButton* m_playerButton;
    QWidget* m_accountColorIndicator;
    QPoint m_dragStartPos;
};

// Default account checkbox widget
class DefaultAccountCheckbox : public QWidget {
    Q_OBJECT

public:
    explicit DefaultAccountCheckbox(bool isDefault, QWidget* parent = nullptr);
    void setDefault(bool isDefault);
    bool isDefault() const { return m_isDefault; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_isDefault = false;
    bool m_hovered = false;
};

// Account tile widget
class AccountTileWidget : public QWidget {
    Q_OBJECT

public:
    explicit AccountTileWidget(int accountId, const QString& username, const QString& platform,
                                const QColor& accountColor, bool isDefault,
                                const QUrl& profileImageUrl = QUrl(),
                                QWidget* parent = nullptr);

    void setDefault(bool isDefault);
    int accountId() const { return m_accountId; }

signals:
    void defaultClicked(int accountId);

private:
    int m_accountId;
    bool m_isDefault;
    QLabel* m_avatarLabel;
    QLabel* m_nameLabel;
    QLabel* m_platformLabel;
    DefaultAccountCheckbox* m_defaultCheckbox;
};

#endif // CHANNEL_SIDEBAR_H

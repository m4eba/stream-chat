#ifndef EMOTE_PICKER_H
#define EMOTE_PICKER_H

#include <QWidget>
#include <QLineEdit>
#include <QTabBar>
#include <QScrollArea>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHash>
#include <QSet>
#include "core/models/emote.h"
#include "core/models/platform_type.h"

class EmoteGridWidget;
class EmoteCache;
class EmoteUsageDao;

class IconTabBar : public QTabBar {
    Q_OBJECT
public:
    explicit IconTabBar(QWidget* parent = nullptr) : QTabBar(parent) {}

    void setIconTab(int index) { m_iconTabs.insert(index); }

protected:
    QSize tabSizeHint(int index) const override {
        if (m_iconTabs.contains(index)) {
            // Icon-only tabs: 16px icon + padding
            return QSize(32, 28);
        }
        return QTabBar::tabSizeHint(index);
    }

private:
    QSet<int> m_iconTabs;
};

class EmotePicker : public QWidget {
    Q_OBJECT

public:
    explicit EmotePicker(QWidget* parent = nullptr);

    void setChannelId(const QString& channelId);
    void setAccountId(int accountId);
    void setPlatform(PlatformType platform);
    QString channelId() const { return m_channelId; }
    int accountId() const { return m_accountId; }
    PlatformType platform() const { return m_platform; }

    void refreshEmotes();

signals:
    void emoteSelected(const QString& emoteCode);
    void emoteDoubleClicked(const QString& emoteCode);
    void favoriteToggled(const Emote& emote, bool isFavorite);

protected:
    void showEvent(QShowEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    void onSearchTextChanged(const QString& text);
    void onTabChanged(int index);
    void onEmoteClicked(const Emote& emote);
    void onEmoteDoubleClicked(const Emote& emote);
    void onEmoteHovered(const Emote& emote);
    void onEmoteContextMenu(const Emote& emote, const QPoint& pos);

private:
    enum class Tab {
        Frequent,
        Favorites,
        SevenTV,
        BetterTTV,
        FrankerFaceZ,
        Twitch,
        Kick,
        Emoji
    };

    void setupUi();
    void setupTabs();
    int addIconTab(const QString& iconPath, const QString& tooltip);
    void populateGrid(Tab tab);
    void populateSearchResults(const QString& query);
    void populateFrequent();
    void populateFavorites();
    void populateProvider(EmoteProvider provider);
    void signInAgain();
    void populateEmoji();
    void updateStatusBar(const QString& text);

    QString m_channelId;
    int m_accountId = 0;
    PlatformType m_platform = PlatformType::Twitch;
    bool m_isSearching = false;

    // UI components
    QLineEdit* m_searchInput;
    IconTabBar* m_tabBar;
    QScrollArea* m_scrollArea;
    EmoteGridWidget* m_gridWidget;
    QLabel* m_statusLabel;
    QPushButton* m_signInButton;

    // Data
    EmoteCache* emoteCache() const;
    EmoteUsageDao* m_usageDao;
    QHash<Tab, int> m_tabIndexMap;
    QList<Tab> m_visibleTabs;
};

#endif // EMOTE_PICKER_H

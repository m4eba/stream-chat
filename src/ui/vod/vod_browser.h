#ifndef VOD_BROWSER_H
#define VOD_BROWSER_H

#include <QHash>
#include <QWidget>
#include "core/models/channel_key.h"
#include "core/models/vod.h"

class QLabel;
class QPushButton;
class QScrollArea;
struct VodList;

/**
 * All VODs of a channel, page by page.
 */
class VodBrowser : public QWidget {
    Q_OBJECT

public:
    VodBrowser(const ChannelKey& channel, const QString& channelName, QWidget* parent = nullptr);

private:
    void refresh();
    void load();
    void onLoaded(const VodList& list);
    void showPage(int page);
    void showItems();
    void showStatus(const QString& text);
    void play(const Vod& vod, double seconds);

    static constexpr int PAGE_SIZE = 20;
    static constexpr int KEPT_SECONDS = 10 * 60;

    struct State {
        QList<Vod> vods;  // What is loaded, newest first
        QString next;     // To load more. Empty: these are all
        int total = -1;
        int page = 0;
        int scrollPosition = 0;
        QDateTime time;
    };
    // Tabs create their widgets anew when they are shown again
    static QHash<ChannelKey, State> s_states;

    const ChannelKey m_channel;
    const QString m_channelName;
    State m_state;
    bool m_isLoading = false;

    QPushButton* m_gridButton;
    QPushButton* m_rowsButton;
    QPushButton* m_refreshButton;
    QLabel* m_status;
    QScrollArea* m_scrollArea;
    QPushButton* m_previousButton;
    QPushButton* m_nextButton;
    QLabel* m_range;
};

#endif // VOD_BROWSER_H

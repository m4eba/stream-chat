#ifndef VOD_BROWSER_H
#define VOD_BROWSER_H

#include <memory>
#include "core/models/vod.h"
#include "ui/split/pane_view.h"

class QLabel;
class QPushButton;
class QScrollArea;
class VodListSession;

/**
 * All VODs of a channel, page by page.
 */
class VodBrowser : public PaneView {
    Q_OBJECT

public:
    VodBrowser(const ConnectionKey& channel, const QString& channelName, QWidget* parent = nullptr);

    bool hasControlsAtTop() const override { return true; }

private:
    void showPage(int page);
    void showItems();
    void play(const Vod& vod, double seconds);

    static constexpr int PAGE_SIZE = 20;

    const std::shared_ptr<VodListSession> m_session;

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

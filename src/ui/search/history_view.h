#ifndef HISTORY_VIEW_H
#define HISTORY_VIEW_H

#include <QFutureWatcher>
#include <QTimer>
#include <atomic>
#include <memory>
#include "query_view.h"
#include "services/chat_log_search.h"

// Last result of a search. Tabs keep it as ViewType::session, so showing them again doesn't search again.
class SearchSession : public QObject {
    Q_OBJECT

public:
    static std::shared_ptr<SearchSession> get(const QString& input);

    LogSearchResult result;
    QDateTime searchedAt;  // Invalid if there is no result yet
    int limit = 0;
};

// Searches the saved chat logs. Content of a search pane.
class HistoryView : public QueryView {
    Q_OBJECT

public:
    explicit HistoryView(const MessageQuery& query, QWidget* parent = nullptr);
    ~HistoryView() override;

protected:
    void run() override;
    QList<LogEntry> entries() const override { return m_result.entries; }
    QString rowLabel(const LogEntry& entry) const override;

private:
    void startSearch(int limit);
    void onSearchFinished();
    void showResult();
    void loadChannelAssets();
    void updateStatus();

    LogSearchResult m_result;
    QDateTime m_searchedAt;
    int m_limit = 0;

    QFutureWatcher<LogSearchResult> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QTimer m_refreshTimer;  // Collects emote sets that load one by one

    QPushButton* m_moreButton;
    QPushButton* m_refreshButton;
};

#endif // HISTORY_VIEW_H

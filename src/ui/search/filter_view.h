#ifndef FILTER_VIEW_H
#define FILTER_VIEW_H

#include "query_view.h"
#include "services/live_filters.h"

// Messages of the open chats that match a query, as they come in. Content of a filter pane and of
// the floating FilterWindow.
class FilterView : public QueryView {
    Q_OBJECT

public:
    explicit FilterView(const MessageQuery& query, QWidget* parent = nullptr);
    ~FilterView() override;

signals:
    // A name was clicked: the query for this user's messages in the same chats
    void userFilterRequested(const MessageQuery& query, const QPoint& globalPos);

protected:
    void run() override;
    QList<LogEntry> entries() const override;
    QString rowLabel(const LogEntry& entry) const override;

private:
    void refresh();
    void updateStatus();
    void jumpToMessage(const QString& messageId);

    const int m_subscriberId;
    ConnectionKey m_key;
};

#endif // FILTER_VIEW_H

#ifndef QUERY_VIEW_H
#define QUERY_VIEW_H

#include <QTimer>
#include <QWidget>
#include "core/models/message_query.h"
#include "services/log_file.h"
#include "ui/split/split_tree.h"

class ChatPaintView;
class QDropEvent;
class QHBoxLayout;
class QLabel;
class QPushButton;
class SearchBar;

// Search bar with a list of messages below it. Base of the log search and the live filter.
class QueryView : public QWidget {
    Q_OBJECT

public:
    // Opens the query in a tab of the window that origin belongs to
    static void open(QWidget* origin, const MessageQuery& query);

    const MessageQuery& query() const { return m_query; }
    void setQuery(const MessageQuery& query);
    void setDropsEnabled(bool enabled);

signals:
    void queryChanged(const MessageQuery& query);
    void dropReceived(QDropEvent* event, DropZone zone);

protected:
    QueryView(const MessageQuery& query, int typingPauseMs, QWidget* parent);

    virtual void run() = 0;  // The query has changed
    virtual QList<LogEntry> entries() const = 0;              // Oldest first
    virtual QString rowLabel(const LogEntry& entry) const = 0;  // Instead of the time, unless it is empty

    // Shows the entries, with the messages around those that are expanded
    void refreshMessages(const QString& keepId = {});
    // The entry that a row belongs to: itself, or the one whose context it is part of
    QString ownerOf(const QString& messageId) const;
    ChatMessage displayed(const LogEntry& entry, const QString& channelId = {}) const;
    static KickBadges kickSubscriberBadges();

    // The main window or detached window this belongs to, also from within a floating window
    static QWidget* hostWindow(QWidget* widget);
    bool isOneChannel() const;
    QPushButton* addLink(const QString& name, const QString& text);
    void showStatus(const QStringList& parts);
    void showMessages(bool hasMessages, const QString& emptyText);

    MessageQuery m_query;
    ChatPaintView* m_messageView;

private:
    void setupUi();
    void applyInput();
    void toggleContext(const QString& messageId);

    QHash<QString, QList<LogEntry>> m_expanded;  // By entry, with the entry itself in it
    QTimer m_applyTimer;  // Waits for a pause in typing
    SearchBar* m_searchBar;
    QHBoxLayout* m_statusRow;
    QLabel* m_statusLabel;
    QLabel* m_emptyLabel;
};

#endif // QUERY_VIEW_H

#ifndef CHAT_PANE_H
#define CHAT_PANE_H

#include "pane_view.h"

class ChatWidget;

// Live chat of a channel. Keeps the connection alive while it exists
class ChatPane : public PaneView
{
    Q_OBJECT

public:
    ChatPane(const ConnectionKey& key, const QString& channelName, QWidget* parent = nullptr);
    ~ChatPane() override;

    ChatWidget* chat() const { return m_chat; }
    // The pane that shows this chat right now, in the preferred window if there are several
    static ChatPane* findVisible(const ConnectionKey& key, QWidget* preferredWindow);
    QList<QWidget*> headerActions() override;
    void showControls(bool isShown, int top) override;

private:
    void showState(ConnectionState state);
    void openFilter(const QString& username, const QPoint& globalPos);

    ConnectionKey m_key;
    QString m_channelName;
    int m_subscriberId;
    ChatWidget* m_chat;
};

#endif // CHAT_PANE_H

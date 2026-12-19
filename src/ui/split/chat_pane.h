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

    QList<QWidget*> headerWidgets() override;

private:
    void showState(ConnectionState state);

    ConnectionKey m_key;
    QString m_channelName;
    int m_subscriberId;
    ChatWidget* m_chat;
};

#endif // CHAT_PANE_H

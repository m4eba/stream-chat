#ifndef SINGLE_INSTANCE_H
#define SINGLE_INSTANCE_H

#include <QObject>
#include <QLocalServer>
#include <QLocalSocket>

class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(const QString& serverName, QObject* parent = nullptr);
    ~SingleInstance();

    // Returns true if this is the primary instance
    bool tryStart();

    // Send message to the primary instance (called by secondary)
    void sendMessage(const QString& message);

signals:
    // Emitted when a message is received from a secondary instance
    void messageReceived(const QString& message);

private slots:
    void onNewConnection();

private:
    QString m_serverName;
    QLocalServer* m_server = nullptr;
};

#endif // SINGLE_INSTANCE_H

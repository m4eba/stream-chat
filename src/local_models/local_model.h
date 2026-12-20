#ifndef LOCAL_MODEL_H
#define LOCAL_MODEL_H

#include <QCryptographicHash>
#include <QList>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <memory>

// Models for the servers on this computer, downloaded when needed
struct LocalModel {
    QString name;
    QString description;
    QString folder;
    QString source;  // Where it is downloaded from, without the file
    QString file;
    qint64 size;
    QByteArray sha256;

    static const QList<LocalModel>& speechModels();
    static LocalModel speech(const QString& name);  // The default one if there is no such model
    static const LocalModel& translation();
    static const LocalModel& speakers();  // Tells them apart

    QString title() const { return description.section(" - ", 0, 0); }
    bool isStreaming() const { return name == "nemotron"; }  // Recognizes speech word by word in any case
    bool translates() const { return name != "nemotron" && name != "turbo"; }  // Speech to English
    QString path() const;
    bool isInstalled() const;
};

// One download at a time
class ModelDownload : public QObject {
    Q_OBJECT

public:
    // Continues when the settings are closed
    static ModelDownload* shared();

    explicit ModelDownload(QObject* parent = nullptr) : QObject(parent) {}
    ~ModelDownload() override { cancel(); }

    void start(const LocalModel& model);
    void cancel();
    // Null if nothing is being downloaded
    const LocalModel* running() const { return m_reply ? &m_model : nullptr; }
    qint64 received() const { return m_received; }

signals:
    void changed();
    void finished(const QString& error);  // Empty if it worked

private:
    void store();
    void finish();

    LocalModel m_model;
    qint64 m_received = 0;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QSaveFile> m_file;
    std::unique_ptr<QCryptographicHash> m_hash;
};

#endif // LOCAL_MODEL_H

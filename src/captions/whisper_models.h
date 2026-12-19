#ifndef WHISPER_MODELS_H
#define WHISPER_MODELS_H

#include <QCryptographicHash>
#include <QList>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <memory>

// Speech models for the recognition server, downloaded when needed
struct WhisperModel {
    QString name;
    QString description;
    QString file;
    qint64 size;
    QByteArray sha256;

    static const QList<WhisperModel>& all();
    static WhisperModel find(const QString& name);  // The default one if there is no such model

    QString path() const;
    bool isInstalled() const;
};

// One download at a time
class WhisperModelDownload : public QObject {
    Q_OBJECT

public:
    static constexpr const char* URL = "https://huggingface.co/ggerganov/whisper.cpp/resolve/"
                                       "5359861c739e955e79d9a303bcbc70fb988958b1/";

    // Continues when the settings are closed
    static WhisperModelDownload* shared();

    explicit WhisperModelDownload(QObject* parent = nullptr) : QObject(parent) {}
    ~WhisperModelDownload() override { cancel(); }

    void start(const WhisperModel& model, const QString& baseUrl = URL);
    void cancel();
    // Empty if nothing is being downloaded
    QString runningModel() const { return m_reply ? m_model.name : QString(); }

signals:
    void progress(qint64 received);
    void finished(const QString& error);  // Empty if it worked

private:
    void store();
    void finish();

    WhisperModel m_model;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QSaveFile> m_file;
    std::unique_ptr<QCryptographicHash> m_hash;
};

#endif // WHISPER_MODELS_H

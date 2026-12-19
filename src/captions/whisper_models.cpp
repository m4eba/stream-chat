#include "whisper_models.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include "core/shared_network.h"

const QList<WhisperModel>& WhisperModel::all()
{
    static const QList<WhisperModel> models = {
        {"tiny", "Tiny - fastest, many mistakes", "ggml-tiny-q5_1.bin", 32152673,
         "818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7"},
        {"base", "Base - for most CPUs", "ggml-base-q5_1.bin", 59707625,
         "422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898"},
        {"small", "Small - for fast CPUs", "ggml-small-q5_1.bin", 190085487,
         "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb"},
        {"medium", "Medium - needs a GPU", "ggml-medium-q5_0.bin", 539212467,
         "19fea4b380c3a618ec4723c3eef2eb785ffba0d0538cf43f8f235e7b3b34220f"},
        {"turbo", "Large Turbo - best, needs a GPU", "ggml-large-v3-turbo-q5_0.bin", 574041195,
         "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"},
    };
    return models;
}

WhisperModel WhisperModel::find(const QString& name)
{
    for (const WhisperModel& model : all())
        if (model.name == name) return model;
    return find("base");
}

QString WhisperModel::path() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/whisper/" + file;
}

bool WhisperModel::isInstalled() const
{
    return QFileInfo::exists(path());
}

WhisperModelDownload* WhisperModelDownload::shared()
{
    static auto* download = new WhisperModelDownload(sharedNetworkManager());
    return download;
}

void WhisperModelDownload::start(const WhisperModel& model, const QString& baseUrl)
{
    cancel();
    m_model = model;
    QDir().mkpath(QFileInfo(model.path()).path());
    m_file = std::make_unique<QSaveFile>(model.path());
    if (!m_file->open(QIODevice::WriteOnly)) {
        emit finished("Can't write " + model.path() + ": " + m_file->errorString());
        return;
    }
    m_hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);

    m_reply = sharedNetworkManager()->get(QNetworkRequest(QUrl(baseUrl + model.file)));
    connect(m_reply, &QNetworkReply::readyRead, this, &WhisperModelDownload::store);
    connect(m_reply, &QNetworkReply::downloadProgress, this, &WhisperModelDownload::progress);
    connect(m_reply, &QNetworkReply::finished, this, &WhisperModelDownload::finish);
}

void WhisperModelDownload::cancel()
{
    if (!m_reply) return;
    m_reply->disconnect(this);
    m_reply->abort();
    m_reply = nullptr;
    m_file.reset();  // Deletes what was written
}

void WhisperModelDownload::store()
{
    const QByteArray data = m_reply->readAll();
    m_hash->addData(data);
    m_file->write(data);
}

void WhisperModelDownload::finish()
{
    QString error;
    if (m_reply->error() != QNetworkReply::NoError) {
        error = "Download failed: " + m_reply->errorString();
    } else {
        store();
        if (m_hash->result().toHex() != m_model.sha256) error = "The downloaded file is damaged";
        else if (!m_file->commit()) error = "Can't write the model: " + m_file->errorString();
    }
    m_reply = nullptr;
    m_file.reset();
    emit finished(error);
}

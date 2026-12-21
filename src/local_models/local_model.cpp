#include "local_model.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include "core/shared_network.h"

const QList<LocalModel>& LocalModel::speechModels()
{
    static const QString whisper = "https://huggingface.co/ggerganov/whisper.cpp/resolve/"
                                   "5359861c739e955e79d9a303bcbc70fb988958b1/";
    static const QList<LocalModel> models = {
        {"nemotron", "Nemotron Streaming - every word at once, needs a GPU or fast CPU", "whisper",
         "https://huggingface.co/mudler/parakeet-cpp-gguf/resolve/07a08a3a405d20c5434b9a1442f6e6cf571f57ad/",
         "nemotron-3.5-asr-streaming-0.6b-q4_k.gguf", 718102624,
         "5ad85eb3f3014c1a300d67b7ccbd23c38c4c952405cbe33a861e19fb2775e84b"},
        {"tiny", "Whisper Tiny - fastest, many mistakes", "whisper",
         whisper, "ggml-tiny-q5_1.bin", 32152673,
         "818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7"},
        {"base", "Whisper Base - for most CPUs", "whisper",
         whisper, "ggml-base-q5_1.bin", 59707625,
         "422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898"},
        {"small", "Whisper Small - for fast CPUs", "whisper",
         whisper, "ggml-small-q5_1.bin", 190085487,
         "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb"},
        {"medium", "Whisper Medium - needs a GPU", "whisper",
         whisper, "ggml-medium-q5_0.bin", 539212467,
         "19fea4b380c3a618ec4723c3eef2eb785ffba0d0538cf43f8f235e7b3b34220f"},
        {"turbo", "Whisper Large Turbo - best, needs a GPU", "whisper",
         whisper, "ggml-large-v3-turbo-q5_0.bin", 574041195,
         "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"},
    };
    return models;
}

LocalModel LocalModel::speech(const QString& name)
{
    for (const LocalModel& model : speechModels())
        if (model.name == name) return model;
    return speech("base");
}

const LocalModel& LocalModel::translation()
{
    static const LocalModel model = {
        "hy-mt3", "Hy-MT3 1.8B", "translation",
        "https://huggingface.co/tencent/Hy-MT3-1.8B-GGUF/resolve/02969629feae5b30a9c084179517a5de188f8862/",
        "Hy-MT3-1.8B-Q4_K_M.gguf", 1348432160, "bae6e591103654ff43ef0de7d1492f6e6df1f955505f6bb2cc52e86fc399a942"};
    return model;
}

const LocalModel& LocalModel::speakers()
{
    static const LocalModel model = {
        "speakers", "Nemotron Diarization", "whisper",
        "https://huggingface.co/mudler/parakeet-cpp-gguf/resolve/07a08a3a405d20c5434b9a1442f6e6cf571f57ad/",
        "nemotron-3-diarization-q8_0.gguf", 108674624,
        "76c5bb1fb20d82706142ad32769b7ab496d2458489473a000fd7074c52ceec22"};
    return model;
}

QString LocalModel::path() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + '/' + folder + '/' + file;
}

bool LocalModel::isInstalled() const
{
    return QFileInfo::exists(path());
}

ModelDownload* ModelDownload::shared()
{
    static auto* download = new ModelDownload(sharedNetworkManager());
    return download;
}

void ModelDownload::start(const LocalModel& model)
{
    cancel();
    m_model = model;
    m_received = 0;
    QDir().mkpath(QFileInfo(model.path()).path());
    m_file = std::make_unique<QSaveFile>(model.path());
    if (!m_file->open(QIODevice::WriteOnly)) {
        emit finished("Can't write " + model.path() + ": " + m_file->errorString());
        return;
    }
    m_hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);

    m_reply = sharedNetworkManager()->get(QNetworkRequest(QUrl(model.source + model.file)));
    connect(m_reply, &QNetworkReply::readyRead, this, &ModelDownload::store);
    connect(m_reply, &QNetworkReply::finished, this, &ModelDownload::finish);
    emit changed();
}

void ModelDownload::cancel()
{
    if (!m_reply) return;
    m_reply->disconnect(this);
    m_reply->abort();
    m_reply = nullptr;
    m_file.reset();  // Deletes what was written
    emit changed();
}

void ModelDownload::store()
{
    const QByteArray data = m_reply->readAll();
    m_hash->addData(data);
    m_file->write(data);
    m_received += data.size();
    emit changed();
}

void ModelDownload::finish()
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
    emit changed();
    emit finished(error);
}

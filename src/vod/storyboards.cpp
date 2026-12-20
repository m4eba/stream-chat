#include "storyboards.h"
#include <QBuffer>
#include <QImageReader>
#include <QNetworkReply>
#include <QTimer>
#include <algorithm>
#include "core/logging.h"
#include "core/shared_network.h"
#include "services/http_handler.h"
#include "kick_vods.h"
#include "vod_api.h"

Storyboards* Storyboards::s_instance = nullptr;

Storyboards* Storyboards::instance()
{
    if (!s_instance) s_instance = new Storyboards();
    return s_instance;
}

void Storyboards::shutdown()
{
    delete s_instance;
    s_instance = nullptr;
}

Storyboards::Storyboards()
{
    m_sheets.setMaxCost(KEPT_KILOBYTES);
}

bool Storyboards::isMissing(const Vod& vod) const
{
    const auto storyboard = m_storyboards.constFind(keyOf(vod));
    return storyboard != m_storyboards.cend() && !storyboard->isValid();
}

QImage Storyboards::picture(const Vod& vod, double seconds)
{
    if (!vod.isValid()) return {};
    const Key key = keyOf(vod);
    const auto known = m_storyboards.constFind(key);
    if (known == m_storyboards.cend()) {
        if (m_loading.contains(key)) return {};
        m_loading.insert(key);
        VodApi::loadStoryboard(vod, this, [this, key, vod](const std::optional<Storyboard>& storyboard) {
            if (!storyboard) return QTimer::singleShot(RETRY_DELAY, this, [this, key] { m_loading.remove(key); });
            m_loading.remove(key);
            if (m_storyboards.size() >= KEPT_STORYBOARDS) m_storyboards.clear();
            m_storyboards.insert(key, *storyboard);
            emit loaded(vod.platform, vod.id);
        });
        return {};
    }
    if (!known->isValid()) return {};

    const int index = known->indexAt(seconds);
    const QUrl sheetUrl = known->sheets.value(known->sheetOf(index));
    if (!sheetUrl.isValid()) return {};
    if (const QImage* sheet = m_sheets.object(sheetUrl)) {
        m_lastPicture = {key, sheet->copy(known->tileRect(index))};
        return m_lastPicture.second;
    }
    // Single pictures are large: only one at a time, and then the one that is wanted by then
    if (!known->hasSinglePictures() || m_loadingSheets.value(key).isEmpty()) loadSheet(vod, sheetUrl);
    return m_lastPicture.first == key ? m_lastPicture.second : QImage();
}

void Storyboards::loadSheet(const Vod& vod, const QUrl& url)
{
    QSet<QUrl>& loading = m_loadingSheets[keyOf(vod)];
    if (loading.contains(url) || m_missingSheets.contains(url)) return;
    loading.insert(url);
    if (vod.platform == PlatformType::Kick) {
        HttpHandler::instance()->getImpersonated(url.toString(), this, [=](HttpHandler::Result result, const QByteArray& data) {
            onSheet(vod, url, data, result != HttpHandler::Result::Success && result != HttpHandler::Result::HttpError);
        });
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    connect(reply, &QNetworkReply::finished, this, [=] {
        onSheet(vod, url, reply->readAll(), reply->error() != QNetworkReply::NoError && !isRefused(*reply));
    });
}

void Storyboards::sheetDone(const Key& key, const QUrl& url)
{
    m_loadingSheets[key].remove(url);
    if (m_loadingSheets.value(key).isEmpty()) m_loadingSheets.remove(key);
}

void Storyboards::onSheet(const Vod& vod, const QUrl& url, const QByteArray& data, bool canRetry)
{
    const Key key = keyOf(vod);
    if (canRetry) return QTimer::singleShot(RETRY_DELAY, this, [=] { sheetDone(key, url); });
    sheetDone(key, url);

    const Storyboard storyboard = m_storyboards.value(key);
    QBuffer buffer;
    buffer.setData(data);
    QImageReader reader(&buffer);
    if (storyboard.isValid() && storyboard.hasSinglePictures()) reader.setScaledSize(storyboard.tile);
    const QImage sheet = reader.read();
    if (sheet.isNull()) {
        qCDebug(lcPlayer) << "[Storyboards] Can't load" << url;
        m_missingSheets.insert(url);
        onMissingSheet(vod);
    } else {
        m_sheets.insert(url, new QImage(sheet), int(sheet.sizeInBytes() / 1024));
    }
    emit loaded(vod.platform, vod.id);
}

void Storyboards::onMissingSheet(const Vod& vod)
{
    const auto storyboard = m_storyboards.find(keyOf(vod));
    if (storyboard == m_storyboards.end() || !storyboard->isValid()) return;
    const bool hasPictures = std::any_of(storyboard->sheets.cbegin(), storyboard->sheets.cend(),
                                         [this](const QUrl& url) { return m_sheets.contains(url); });
    if (hasPictures) return;
    if (vod.platform == PlatformType::Kick && !storyboard->hasSinglePictures())
        *storyboard = KickVods::singlePictures(*storyboard);
    else
        *storyboard = {};
}

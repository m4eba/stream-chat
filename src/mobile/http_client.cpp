#include "http_client.h"
#include <QSslConfiguration>

HttpClient* HttpClient::s_instance = nullptr;

HttpClient* HttpClient::instance()
{
    if (!s_instance) {
        s_instance = new HttpClient();
    }
    return s_instance;
}

HttpClient::HttpClient(QObject* parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
    setBrowser(Browser::Chrome);
}

void HttpClient::setBrowser(Browser browser)
{
    m_browser = browser;

    switch (browser) {
    case Browser::Chrome:
        m_userAgent = "Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 "
                      "(KHTML, like Gecko) Chrome/121.0.0.0 Mobile Safari/537.36";
        break;
    case Browser::Firefox:
        m_userAgent = "Mozilla/5.0 (Android 14; Mobile; rv:122.0) Gecko/122.0 Firefox/122.0";
        break;
    case Browser::Safari:
        m_userAgent = "Mozilla/5.0 (iPhone; CPU iPhone OS 17_3 like Mac OS X) "
                      "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.2 Mobile/15E148 Safari/604.1";
        break;
    }
}

void HttpClient::applyBrowserHeaders(QNetworkRequest& request)
{
    request.setHeader(QNetworkRequest::UserAgentHeader, m_userAgent);
    request.setRawHeader("Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8");
    request.setRawHeader("Accept-Language", "en-US,en;q=0.5");
    request.setRawHeader("Accept-Encoding", "gzip, deflate, br");
    request.setRawHeader("DNT", "1");
    request.setRawHeader("Connection", "keep-alive");
    request.setRawHeader("Upgrade-Insecure-Requests", "1");
    request.setRawHeader("Sec-Fetch-Dest", "document");
    request.setRawHeader("Sec-Fetch-Mode", "navigate");
    request.setRawHeader("Sec-Fetch-Site", "none");
    request.setRawHeader("Sec-Fetch-User", "?1");

    // SSL configuration
    QSslConfiguration sslConfig = QSslConfiguration::defaultConfiguration();
    sslConfig.setProtocol(QSsl::TlsV1_2OrLater);
    request.setSslConfiguration(sslConfig);
}

void HttpClient::applyCustomHeaders(QNetworkRequest& request, const QMap<QString, QString>& headers)
{
    for (auto it = headers.begin(); it != headers.end(); ++it) {
        request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    }
}

QNetworkReply* HttpClient::get(const QUrl& url, const QMap<QString, QString>& headers)
{
    QNetworkRequest request(url);
    applyBrowserHeaders(request);
    applyCustomHeaders(request, headers);
    return m_manager->get(request);
}

QNetworkReply* HttpClient::post(const QUrl& url, const QByteArray& data, const QMap<QString, QString>& headers)
{
    QNetworkRequest request(url);
    applyBrowserHeaders(request);
    applyCustomHeaders(request, headers);

    if (!request.hasRawHeader("Content-Type")) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    }

    return m_manager->post(request, data);
}

QNetworkReply* HttpClient::put(const QUrl& url, const QByteArray& data, const QMap<QString, QString>& headers)
{
    QNetworkRequest request(url);
    applyBrowserHeaders(request);
    applyCustomHeaders(request, headers);

    if (!request.hasRawHeader("Content-Type")) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    }

    return m_manager->put(request, data);
}

QNetworkReply* HttpClient::del(const QUrl& url, const QMap<QString, QString>& headers)
{
    QNetworkRequest request(url);
    applyBrowserHeaders(request);
    applyCustomHeaders(request, headers);
    return m_manager->deleteResource(request);
}

void HttpClient::getAsync(const QUrl& url, Callback callback, const QMap<QString, QString>& headers)
{
    QNetworkReply* reply = get(url, headers);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        if (reply->error() == QNetworkReply::NoError) {
            callback(reply->readAll(), QString());
        } else {
            callback(QByteArray(), reply->errorString());
        }
        reply->deleteLater();
    });
}

void HttpClient::postAsync(const QUrl& url, const QByteArray& data, Callback callback,
                           const QMap<QString, QString>& headers)
{
    QNetworkReply* reply = post(url, data, headers);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        if (reply->error() == QNetworkReply::NoError) {
            callback(reply->readAll(), QString());
        } else {
            callback(QByteArray(), reply->errorString());
        }
        reply->deleteLater();
    });
}

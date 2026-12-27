#include "http_handler.h"
#include <QPointer>
#include "core/logging.h"

#ifdef MOBILE_BUILD
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#else
#include "curl_multi_handler.h"
#endif

HttpHandler* HttpHandler::s_instance = nullptr;

#ifdef MOBILE_BUILD
// Mobile implementation using QNetworkAccessManager
class HttpHandler::Impl {
public:
    QNetworkAccessManager* nam = nullptr;

    void init() {
        nam = new QNetworkAccessManager();
    }

    ~Impl() {
        delete nam;
    }

    void get(const QString& url, HttpHandler::Callback callback, bool impersonated, const QString& target = QString(),
             const QString& bearerToken = QString()) {
        Q_UNUSED(target)
        QNetworkRequest request(url);
        request.setTransferTimeout(30000);

        // Set browser-like headers
        if (impersonated) {
            request.setRawHeader("User-Agent",
                "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36");
            request.setRawHeader("Accept",
                "text/html,application/xhtml+xml,application/xml;q=0.9,"
                "image/avif,image/webp,image/apng,*/*;q=0.8");
            request.setRawHeader("Accept-Language", "en-US,en;q=0.9");
            request.setRawHeader("Sec-Ch-Ua",
                "\"Not_A Brand\";v=\"8\", \"Chromium\";v=\"120\", \"Google Chrome\";v=\"120\"");
            request.setRawHeader("Sec-Ch-Ua-Mobile", "?0");
            request.setRawHeader("Sec-Ch-Ua-Platform", "\"Windows\"");
            request.setRawHeader("Sec-Fetch-Dest", "document");
            request.setRawHeader("Sec-Fetch-Mode", "navigate");
            request.setRawHeader("Sec-Fetch-Site", "none");
            request.setRawHeader("Sec-Fetch-User", "?1");
        } else {
            request.setRawHeader("User-Agent", "StreamChat/1.0");
        }

        if (!bearerToken.isEmpty()) request.setRawHeader("Authorization", "Bearer " + bearerToken.toUtf8());

        QNetworkReply* reply = nam->get(request);

        QObject::connect(reply, &QNetworkReply::finished, [reply, callback]() {
            Result result = Result::Success;

            if (reply->error() != QNetworkReply::NoError) {
                switch (reply->error()) {
                    case QNetworkReply::TimeoutError:
                        result = Result::Timeout;
                        break;
                    case QNetworkReply::SslHandshakeFailedError:
                        result = Result::SSLError;
                        break;
                    default:
                        result = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400
                            ? Result::HttpError : Result::NetworkError;
                        break;
                }
            }

            QByteArray data = reply->readAll();
            reply->deleteLater();

            if (callback) {
                callback(result, data);
            }
        });
    }
};

#else
// Desktop implementation using curl-impersonate
class HttpHandler::Impl {
public:
    void init() {
        // CurlMultiHandler is a singleton, no init needed
    }

    ~Impl() {}

    void get(const QString& url, HttpHandler::Callback callback, bool impersonated, const QString& target = QString(),
             const QString& bearerToken = QString()) {
        auto curlCallback = [callback](CURLcode result, const std::string& response) {
            Result httpResult = Result::Success;

            if (result != CURLE_OK) {
                switch (result) {
                    case CURLE_OPERATION_TIMEDOUT:
                        httpResult = Result::Timeout;
                        break;
                    case CURLE_SSL_CONNECT_ERROR:
                    case CURLE_SSL_CERTPROBLEM:
                        httpResult = Result::SSLError;
                        break;
                    case CURLE_HTTP_RETURNED_ERROR:
                        httpResult = Result::HttpError;
                        break;
                    default:
                        httpResult = Result::NetworkError;
                        break;
                }
            }

            if (callback) {
                callback(httpResult, QByteArray::fromStdString(response));
            }
        };

        if (impersonated) {
            CurlMultiHandler::instance()->getImpersonated(url, curlCallback, target, bearerToken);
        } else {
            CurlMultiHandler::instance()->get(url, curlCallback);
        }
    }
};
#endif

HttpHandler* HttpHandler::instance()
{
    if (!s_instance) {
        s_instance = new HttpHandler();
    }
    return s_instance;
}

HttpHandler::HttpHandler(QObject* parent)
    : QObject(parent)
    , d(new Impl())
{
    d->init();
}

HttpHandler::~HttpHandler()
{
    delete d;
}

void HttpHandler::get(const QString& url, Callback callback)
{
    d->get(url, callback, false);
}

void HttpHandler::getImpersonated(const QString& url, Callback callback, const QString& target)
{
    d->get(url, callback, true, target);
}

void HttpHandler::get(const QString& url, QObject* context, Callback callback)
{
    QPointer<QObject> guard(context);
    get(url, [guard, callback](Result result, const QByteArray& data) {
        if (guard && callback) callback(result, data);
    });
}

void HttpHandler::getImpersonated(const QString& url, QObject* context,
                                Callback callback, const QString& target)
{
    QPointer<QObject> guard(context);
    getImpersonated(url, [guard, callback](Result result, const QByteArray& data) {
        if (guard && callback) callback(result, data);
    }, target);
}

void HttpHandler::getImpersonatedAs(const QString& bearerToken, const QString& url, QObject* context, Callback callback)
{
    QPointer<QObject> guard(context);
    d->get(url, [guard, callback](Result result, const QByteArray& data) {
        if (guard && callback) callback(result, data);
    }, true, "chrome116", bearerToken);
}

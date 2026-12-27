#ifndef HTTP_HANDLER_H
#define HTTP_HANDLER_H

#include <QObject>
#include <QString>
#include <functional>

/**
 * Platform-agnostic HTTP handler.
 * Uses curl-impersonate on desktop, QNetworkAccessManager on mobile.
 */
class HttpHandler : public QObject {
    Q_OBJECT

public:
    enum class Result {
        Success = 0,
        NetworkError,
        HttpError,  // The server answered with an error
        Timeout,
        SSLError,
        Unknown
    };

    using Callback = std::function<void(Result, const QByteArray&)>;

    static HttpHandler* instance();

    // Simple GET request
    void get(const QString& url, Callback callback);
    void get(const QString& url, QObject* context, Callback callback);

    // GET with browser impersonation (Cloudflare bypass)
    void getImpersonated(const QString& url, Callback callback,
                         const QString& target = "chrome116");
    void getImpersonated(const QString& url, QObject* context, Callback callback,
                         const QString& target = "chrome116");
    // The same with a login, sent as bearer token
    void getImpersonatedAs(const QString& bearerToken, const QString& url, QObject* context, Callback callback);

private:
    explicit HttpHandler(QObject* parent = nullptr);
    ~HttpHandler();

    class Impl;
    Impl* d;

    static HttpHandler* s_instance;
};

#endif // HTTP_HANDLER_H

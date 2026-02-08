#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>
#include <QByteArray>
#include <QMap>
#include <functional>

/**
 * HTTP client abstraction for mobile builds.
 *
 * On desktop, we use curl-impersonate for browser fingerprint spoofing.
 * On mobile, we use QNetworkAccessManager with browser-like headers.
 */
class HttpClient : public QObject {
    Q_OBJECT

public:
    static HttpClient* instance();

    // Browser user agent to spoof
    enum class Browser {
        Chrome,
        Firefox,
        Safari
    };

    void setBrowser(Browser browser);

    // HTTP methods
    QNetworkReply* get(const QUrl& url, const QMap<QString, QString>& headers = {});
    QNetworkReply* post(const QUrl& url, const QByteArray& data, const QMap<QString, QString>& headers = {});
    QNetworkReply* put(const QUrl& url, const QByteArray& data, const QMap<QString, QString>& headers = {});
    QNetworkReply* del(const QUrl& url, const QMap<QString, QString>& headers = {});

    // Convenience methods with callbacks
    using Callback = std::function<void(const QByteArray& data, const QString& error)>;
    void getAsync(const QUrl& url, Callback callback, const QMap<QString, QString>& headers = {});
    void postAsync(const QUrl& url, const QByteArray& data, Callback callback, const QMap<QString, QString>& headers = {});

    // Get manager for custom requests
    QNetworkAccessManager* networkManager() { return m_manager; }

private:
    explicit HttpClient(QObject* parent = nullptr);
    void applyBrowserHeaders(QNetworkRequest& request);
    void applyCustomHeaders(QNetworkRequest& request, const QMap<QString, QString>& headers);

    static HttpClient* s_instance;
    QNetworkAccessManager* m_manager;
    Browser m_browser = Browser::Chrome;
    QString m_userAgent;
};

#endif // HTTP_CLIENT_H

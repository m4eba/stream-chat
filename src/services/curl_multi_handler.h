#ifndef CURL_MULTI_HANDLER_H
#define CURL_MULTI_HANDLER_H

// Curl is only available on desktop builds
#ifndef MOBILE_BUILD

#include <QObject>
#include <QTimer>
#include <QSocketNotifier>
#include <QMap>
#include <functional>
#include <curl/curl.h>

struct CurlRequest {
    CURL* easy = nullptr;
    std::string response;
    std::function<void(CURLcode, const std::string&)> callback;
    QString url;
    void* userData = nullptr;
};

class CurlMultiHandler : public QObject {
    Q_OBJECT

public:
    static CurlMultiHandler* instance();

    // Start an async request, callback is called when done
    void get(const QString& url, std::function<void(CURLcode, const std::string&)> callback);

    // Start an async request with browser impersonation (for Cloudflare bypass)
    void getImpersonated(const QString& url, std::function<void(CURLcode, const std::string&)> callback,
                         const QString& target = "chrome116", const QString& bearerToken = {});

private:
    explicit CurlMultiHandler(QObject* parent = nullptr);
    ~CurlMultiHandler();

    void checkCompleted();
    void setupEasyHandle(CURL* easy, CurlRequest* request);

    // Curl callbacks (static)
    static int socketCallback(CURL* easy, curl_socket_t sock, int action, void* userp, void* socketp);
    static int timerCallback(CURLM* multi, long timeout_ms, void* userp);
    static size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata);

    // Instance methods called from static callbacks
    void handleSocketAction(CURL* easy, curl_socket_t sock, int action);
    void handleTimeout(long timeout_ms);

    CURLM* m_multi = nullptr;
    QTimer* m_timer = nullptr;
    QMap<curl_socket_t, QSocketNotifier*> m_readNotifiers;
    QMap<curl_socket_t, QSocketNotifier*> m_writeNotifiers;
    QMap<CURL*, CurlRequest*> m_requests;

    static CurlMultiHandler* s_instance;
};

#endif // MOBILE_BUILD

#endif // CURL_MULTI_HANDLER_H

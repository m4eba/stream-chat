#include "curl_multi_handler.h"
#include "core/logging.h"
#include <QFileInfo>
#include <climits>

CurlMultiHandler* CurlMultiHandler::s_instance = nullptr;

CurlMultiHandler* CurlMultiHandler::instance()
{
    if (!s_instance) {
        s_instance = new CurlMultiHandler();
    }
    return s_instance;
}

CurlMultiHandler::CurlMultiHandler(QObject* parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    m_multi = curl_multi_init();

    // Set up socket callback
    curl_multi_setopt(m_multi, CURLMOPT_SOCKETFUNCTION, socketCallback);
    curl_multi_setopt(m_multi, CURLMOPT_SOCKETDATA, this);

    // Set up timer callback
    curl_multi_setopt(m_multi, CURLMOPT_TIMERFUNCTION, timerCallback);
    curl_multi_setopt(m_multi, CURLMOPT_TIMERDATA, this);

    m_timer->setSingleShot(true);

    // Connect timer
    connect(m_timer, &QTimer::timeout, this, [this]() {
        int running;
        curl_multi_socket_action(m_multi, CURL_SOCKET_TIMEOUT, 0, &running);
        checkCompleted();
    });
}

CurlMultiHandler::~CurlMultiHandler()
{
    // Clean up all pending requests
    for (auto* request : m_requests) {
        curl_multi_remove_handle(m_multi, request->easy);
        curl_easy_cleanup(request->easy);
        delete request;
    }
    m_requests.clear();

    // Clean up notifiers
    qDeleteAll(m_readNotifiers);
    qDeleteAll(m_writeNotifiers);

    curl_multi_cleanup(m_multi);
    curl_global_cleanup();
}

void CurlMultiHandler::get(const QString& url, std::function<void(CURLcode, const std::string&)> callback)
{
    CURL* easy = curl_easy_init();
    if (!easy) {
        qCDebug(lcNetwork) << "[CurlMulti] Failed to init easy handle for:" << url;
        if (callback) callback(CURLE_FAILED_INIT, "");
        return;
    }

    auto* request = new CurlRequest();
    request->easy = easy;
    request->callback = callback;
    request->url = url;

    setupEasyHandle(easy, request);
    curl_easy_setopt(easy, CURLOPT_URL, url.toStdString().c_str());

    m_requests.insert(easy, request);
    CURLMcode rc = curl_multi_add_handle(m_multi, easy);

    qCDebug(lcNetwork) << "[CurlMulti] Started request:" << url << "add_handle rc:" << rc;

    // Kick off the request immediately
    int running;
    curl_multi_socket_action(m_multi, CURL_SOCKET_TIMEOUT, 0, &running);
    qCDebug(lcNetwork) << "[CurlMulti] After initial socket_action, running:" << running;
}

void CurlMultiHandler::getImpersonated(const QString& url, std::function<void(CURLcode, const std::string&)> callback,
                                        const QString& target, const QString& bearerToken)
{
    CURL* easy = curl_easy_init();
    if (!easy) {
        qCDebug(lcNetwork) << "[CurlMulti] Failed to init easy handle for:" << url;
        if (callback) callback(CURLE_FAILED_INIT, "");
        return;
    }

    auto* request = new CurlRequest();
    request->easy = easy;
    request->callback = callback;
    request->url = url;

    // Set impersonation BEFORE other options (it configures TLS fingerprint, headers, etc.)
    curl_easy_setopt(easy, CURLOPT_IMPERSONATE, target.toStdString().c_str());

    setupEasyHandle(easy, request);
    if (!bearerToken.isEmpty()) {
        curl_easy_setopt(easy, CURLOPT_HTTPAUTH, CURLAUTH_BEARER);
        curl_easy_setopt(easy, CURLOPT_XOAUTH2_BEARER, bearerToken.toStdString().c_str());
    }
    curl_easy_setopt(easy, CURLOPT_URL, url.toStdString().c_str());

    m_requests.insert(easy, request);
    CURLMcode rc = curl_multi_add_handle(m_multi, easy);

    qCDebug(lcNetwork) << "[CurlMulti] Started impersonated request:" << url << "target:" << target << "add_handle rc:" << rc;

    // Kick off the request immediately
    int running;
    curl_multi_socket_action(m_multi, CURL_SOCKET_TIMEOUT, 0, &running);
}

void CurlMultiHandler::setupEasyHandle(CURL* easy, CurlRequest* request)
{
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, request);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(easy, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);  // Force IPv4
    curl_easy_setopt(easy, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(easy, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, 10L);

    // Accept compressed responses - curl will auto-decompress
    curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "gzip, deflate");

    // SSL settings - use system CA bundle
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 2L);
#ifdef Q_OS_LINUX
    // curl was built for the path that most distributions have, but openSUSE has another
    static const bool isSuse = !QFileInfo::exists("/etc/ssl/certs/ca-certificates.crt")
                               && QFileInfo::exists("/etc/ssl/ca-bundle.pem");
    if (isSuse) curl_easy_setopt(easy, CURLOPT_CAINFO, "/etc/ssl/ca-bundle.pem");
#endif
}

size_t CurlMultiHandler::writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* request = static_cast<CurlRequest*>(userdata);
    size_t bytes = size * nmemb;
    request->response.append(ptr, bytes);
    return bytes;
}

int CurlMultiHandler::socketCallback(CURL* easy, curl_socket_t sock, int action, void* userp, void* socketp)
{
    Q_UNUSED(socketp)
    auto* self = static_cast<CurlMultiHandler*>(userp);
    self->handleSocketAction(easy, sock, action);
    return 0;
}

void CurlMultiHandler::handleSocketAction(CURL* easy, curl_socket_t sock, int action)
{
    Q_UNUSED(easy)

    qCDebug(lcNetwork) << "[CurlMulti] handleSocketAction sock:" << sock << "action:" << action;

    // Remove existing notifiers for this socket
    if (m_readNotifiers.contains(sock)) {
        delete m_readNotifiers.take(sock);
    }
    if (m_writeNotifiers.contains(sock)) {
        delete m_writeNotifiers.take(sock);
    }

    if (action == CURL_POLL_REMOVE) {
        qCDebug(lcNetwork) << "[CurlMulti] Socket removed:" << sock;
        return;
    }

    // Create new notifiers based on action
    if (action & CURL_POLL_IN) {
        auto* notifier = new QSocketNotifier(sock, QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, [this, sock]() {
            qCDebug(lcNetwork) << "[CurlMulti] Read ready on socket:" << sock;
            int running;
            curl_multi_socket_action(m_multi, sock, CURL_CSELECT_IN, &running);
            checkCompleted();
        });
        m_readNotifiers.insert(sock, notifier);
    }

    if (action & CURL_POLL_OUT) {
        auto* notifier = new QSocketNotifier(sock, QSocketNotifier::Write, this);
        connect(notifier, &QSocketNotifier::activated, this, [this, sock]() {
            qCDebug(lcNetwork) << "[CurlMulti] Write ready on socket:" << sock;
            int running;
            curl_multi_socket_action(m_multi, sock, CURL_CSELECT_OUT, &running);
            checkCompleted();
        });
        m_writeNotifiers.insert(sock, notifier);
    }
}

int CurlMultiHandler::timerCallback(CURLM* multi, long timeout_ms, void* userp)
{
    Q_UNUSED(multi)
    auto* self = static_cast<CurlMultiHandler*>(userp);
    self->handleTimeout(timeout_ms);
    return 0;
}

void CurlMultiHandler::handleTimeout(long timeout_ms)
{
    qCDebug(lcNetwork) << "[CurlMulti] handleTimeout:" << timeout_ms << "ms";

    if (timeout_ms < 0) {
        m_timer->stop();
    } else {
        m_timer->start(static_cast<int>(qMin(timeout_ms, static_cast<long>(INT_MAX))));
    }
}

void CurlMultiHandler::checkCompleted()
{
    CURLMsg* msg;
    int msgs_left;

    while ((msg = curl_multi_info_read(m_multi, &msgs_left))) {
        if (msg->msg == CURLMSG_DONE) {
            CURL* easy = msg->easy_handle;
            CURLcode result = msg->data.result;

            if (m_requests.contains(easy)) {
                CurlRequest* request = m_requests.take(easy);

                long httpCode = 0;
                curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &httpCode);

                if (result == CURLE_OK) {
                    qCDebug(lcNetwork) << "[CurlMulti] Request completed:" << request->url
                             << "HTTP:" << httpCode
                             << "size:" << request->response.size() << "bytes";
                } else {
                    qCDebug(lcNetwork) << "[CurlMulti] Request FAILED:" << request->url
                             << "error:" << curl_easy_strerror(result)
                             << "HTTP:" << httpCode;
                }

                auto callback = std::move(request->callback);
                auto response = std::move(request->response);
                curl_multi_remove_handle(m_multi, easy);
                curl_easy_cleanup(easy);
                delete request;
                if (callback) callback(result, response);
            }
        }
    }
}

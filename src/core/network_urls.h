#ifndef NETWORK_URLS_H
#define NETWORK_URLS_H

#include <QString>

// Android has no launch environment, so its builds set their own default.
#ifndef STREAMCHAT_DEFAULT_PROXY_URL
#define STREAMCHAT_DEFAULT_PROXY_URL "http://localhost:8688"
#endif

inline QString apiProxyBaseUrl()
{
    auto url = qEnvironmentVariable("STREAMCHAT_PROXY_URL");
    if (url.isEmpty()) url = QStringLiteral(STREAMCHAT_DEFAULT_PROXY_URL);
    while (url.endsWith('/')) url.chop(1);
    return url;
}

#endif

#ifndef NETWORK_URLS_H
#define NETWORK_URLS_H

#include <QString>

inline QString apiProxyBaseUrl()
{
    auto url = qEnvironmentVariable("STREAMCHAT_PROXY_URL");
    if (url.isEmpty()) return QStringLiteral("http://localhost:8688");
    while (url.endsWith('/')) url.chop(1);
    return url;
}

#endif

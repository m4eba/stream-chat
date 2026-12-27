#ifndef NETWORK_URLS_H
#define NETWORK_URLS_H

#include <QString>

inline QString apiProxyBaseUrl()
{
    auto url = qEnvironmentVariable("STREAMCHAT_PROXY_URL");
    if (url.isEmpty()) return QStringLiteral(STREAMCHAT_DEFAULT_PROXY_URL);
    while (url.endsWith('/')) url.chop(1);
    return url;
}

inline QString kickWebBaseUrl()
{
    return qEnvironmentVariable("STREAMCHAT_KICK_WEB_URL", QStringLiteral("https://kick.com"));
}

#endif

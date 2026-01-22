#include "emote.h"
#include <QJsonObject>

Emote::Emote(const QString& id,
             const QString& code,
             EmoteProvider provider,
             const QUrl& url1x,
             const QUrl& url2x,
             const QUrl& url4x,
             bool isAnimated,
             bool isZeroWidth,
             int width,
             int height)
    : m_id(id)
    , m_code(code)
    , m_provider(provider)
    , m_url1x(url1x)
    , m_url2x(url2x)
    , m_url4x(url4x)
    , m_isAnimated(isAnimated)
    , m_isZeroWidth(isZeroWidth)
    , m_width(width)
    , m_height(height)
{
}

QUrl Emote::bestUrl(int size) const
{
    if (size > 56 && !m_url4x.isEmpty()) {
        return m_url4x;
    } else if (size > 28 && !m_url2x.isEmpty()) {
        return m_url2x;
    }
    return m_url1x;
}

QJsonObject Emote::toJson() const
{
    QJsonObject obj;
    obj["id"] = m_id;
    obj["code"] = m_code;
    obj["provider"] = emoteProviderToString(m_provider);
    obj["url1x"] = m_url1x.toString();
    if (!m_url2x.isEmpty()) obj["url2x"] = m_url2x.toString();
    if (!m_url4x.isEmpty()) obj["url4x"] = m_url4x.toString();
    obj["animated"] = m_isAnimated;
    obj["zeroWidth"] = m_isZeroWidth;
    if (m_width > 0) obj["width"] = m_width;
    if (m_height > 0) obj["height"] = m_height;
    return obj;
}

Emote Emote::fromJson(const QJsonObject& obj)
{
    return Emote(
        obj["id"].toString(),
        obj["code"].toString(),
        emoteProviderFromString(obj["provider"].toString()),
        QUrl(obj["url1x"].toString()),
        QUrl(obj["url2x"].toString()),
        QUrl(obj["url4x"].toString()),
        obj["animated"].toBool(),
        obj["zeroWidth"].toBool(),
        obj["width"].toInt(),
        obj["height"].toInt()
    );
}

#include "emote.h"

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

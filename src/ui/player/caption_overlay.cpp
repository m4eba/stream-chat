#include "caption_overlay.h"
#include <QPainter>
#include <QTextLayout>
#include <QtMath>
#include <algorithm>
#include <list>
#include "captions/caption_service.h"
#include "core/caption_trace.h"

namespace {

// Breaks the text into centered lines
QSize layOut(QTextLayout& layout, int width)
{
    QTextOption option(Qt::AlignHCenter);
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    QSizeF size;
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        line.setPosition({0, size.height()});
        size = {qMax(size.width(), line.naturalTextWidth()), size.height() + line.height()};
    }
    layout.endLayout();
    return {qCeil(size.width()), qCeil(size.height())};
}

// The first speaker has the color of transcribed text from the settings, the others one that differs from it
QColor speakerColor(int speaker, const QColor& first)
{
    if (speaker <= 0) return first;
    static const QList<QColor> COLORS = {"#5ac8fa", "#ff9f43", "#7ce38b", "#f783ac",
                                         "#d0a2ff", "#ff6b6b", "#4dd9c0", "#ffd60a"};
    QList<QColor> colors = COLORS;
    colors.removeIf([&first](const QColor& color) {
        return qAbs(color.red() - first.red()) + qAbs(color.green() - first.green())
            + qAbs(color.blue() - first.blue()) < 120;
    });
    return colors[(speaker - 1) % colors.size()];
}

}  // namespace

CaptionOverlay::CaptionOverlay(PlatformType platform, const QString& channelName, bool isLive, QWidget* parent)
    : QWidget(parent)
    , m_platform(platform)
    , m_channelName(channelName)
    , m_isLive(isLive)
{
    setObjectName("captionOverlay");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();

    m_hideTimer.setInterval(200);
    connect(&m_hideTimer, &QTimer::timeout, this, &CaptionOverlay::removeOld);
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, qOverload<>(&QWidget::update));
}

CaptionOverlay::~CaptionOverlay() = default;

void CaptionOverlay::setMode(CaptionMode mode)
{
    m_mode = mode;
    updateStream();
    update();
}

void CaptionOverlay::setPlaying(bool playing)
{
    if (m_playing == playing) return;
    m_playing = playing;
    updateStream();
}

void CaptionOverlay::addSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time)
{
    if (m_stream) m_stream->addSound(samples, position, time);
}

void CaptionOverlay::setPosition(const PlayPosition& position)
{
    CaptionTrace::setPosition(position.seconds);
    if (m_stream) m_stream->setPosition(position);
}

void CaptionOverlay::setBottomMargin(int margin)
{
    m_bottomMargin = margin;
    update();
}

void CaptionOverlay::updateStream()
{
    const bool active = m_playing && m_mode != CaptionMode::Off;
    setVisible(active);
    if (active && !m_stream) {
        m_stream = CaptionService::instance()->createStream(m_platform, m_channelName, m_isLive);
        connect(m_stream.get(), &CaptionStream::captionPreviewed, this, &CaptionOverlay::previewCaption);
        connect(m_stream.get(), &CaptionStream::captionAdded, this, &CaptionOverlay::addCaption);
        connect(m_stream.get(), &CaptionStream::captionTranslated, this, &CaptionOverlay::setTranslation);
        connect(m_stream.get(), &CaptionStream::statusChanged, this, [this] { setStatus(m_stream->status()); });
        setStatus(m_stream->status());
        emit soundWanted(true);
    }
    if (m_stream) m_stream->setTranslated(translates());
    if (!active && m_stream) {
        closeStream();
        emit soundWanted(false);
    }
}

void CaptionOverlay::closeStream()
{
    m_stream.reset();
    m_captions.clear();
    m_hideTimer.stop();
}

void CaptionOverlay::restart()
{
    if (!m_stream) return;
    closeStream();
    updateStream();
    update();
}

CaptionOverlay::Caption& CaptionOverlay::captionFor(const QString& id)
{
    for (Caption& caption : m_captions)
        if (caption.id == id) return caption;
    if (m_captions.size() >= KEPT_CAPTIONS) m_captions.removeFirst();
    m_captions.append({id});
    m_hideTimer.start();
    return m_captions.last();
}

void CaptionOverlay::show(Caption& caption, const QString& text)
{
    const QDateTime read = QDateTime::currentDateTime().addMSecs(qMax(1000, 500 + 50 * int(text.size())));
    const int linger = qRound(1000 * SettingsManager::instance()->captionLinger());
    caption.hideAt = qMax(read, caption.spokenAt).addMSecs(linger);
}

void CaptionOverlay::previewCaption(const QString& id, const QString& text, int certain, int speaker)
{
    Caption& caption = captionFor(id);
    caption.speaker = speaker;
    caption.certain = qBound(0, certain, int(text.size()));
    caption.text = text;
    show(caption, text);
    update();
}

void CaptionOverlay::addCaption(const QString& id, const QString& text, int speaking, int speaker)
{
    Caption& caption = captionFor(id);
    caption.text = text;
    caption.speaker = speaker;
    caption.finished = true;
    caption.spokenAt = QDateTime::currentDateTime().addMSecs(qRound(speaking / m_speed));
    caption.translating = translates();
    caption.translatingEnd = caption.spokenAt.addMSecs(TRANSLATION_TIMEOUT);
    show(caption, text);
    update();
}

void CaptionOverlay::setTranslation(const QString& id, const QString& translation)
{
    for (Caption& caption : m_captions) {
        if (caption.id != id) continue;
        caption.translation = translation;
        caption.translating = false;
        if (m_mode == CaptionMode::Translation || !translation.isEmpty())
            show(caption, translation.isEmpty() ? caption.text : translation);
    }
    update();
}

void CaptionOverlay::setStatus(const QString& status)
{
    m_status = status;
    update();
}

void CaptionOverlay::removeOld()
{
    const QDateTime now = QDateTime::currentDateTime();
    for (int i = m_captions.size() - 1; i >= 0; --i) {
        Caption& caption = m_captions[i];
        if (caption.translating) {
            if (caption.translatingEnd > now) continue;
            caption.translating = false;
            if (m_mode == CaptionMode::Translation) show(caption, caption.text);
        }
        if (caption.hideAt <= now) m_captions.removeAt(i);
    }
    if (m_captions.isEmpty()) m_hideTimer.stop();
    update();
}

QList<CaptionOverlay::Paragraph> CaptionOverlay::paragraphs(const Caption& caption) const
{
    const auto* settings = SettingsManager::instance();
    const QColor color = speakerColor(caption.speaker, settings->captionColor());
    const Paragraph original{caption.text, color, caption.finished ? -1 : caption.certain};
    const Paragraph translation{caption.translation,
                                caption.speaker < 0 ? settings->captionTranslationColor() : color};

    if (m_mode == CaptionMode::Translation && (caption.translating || !caption.finished)) return {};
    if (caption.hideAt <= QDateTime::currentDateTime()) return {};  // Its translation may still come
    if (m_mode == CaptionMode::Original) return {original};
    if (caption.translation.isEmpty()) return {original};
    if (m_mode == CaptionMode::Translation) return {translation};
    return {original, translation};
}

QList<CaptionOverlay::Block> CaptionOverlay::shownCaptions() const
{
    QList<Block> waiting;
    QList<Block> complete;
    for (int i = m_captions.size() - 1; i >= 0; --i) {
        const Caption& caption = m_captions[i];
        const QList<Paragraph> text = paragraphs(caption);
        if (text.isEmpty()) continue;
        const bool waits = m_mode == CaptionMode::Both && (caption.translating || !caption.finished);
        (waits ? waiting : complete).append({i, text});
    }
    // Translations come late. What is said meanwhile must not replace them before they are read
    complete.resize(qMin<qsizetype>(complete.size(), SHOWN_CAPTIONS));
    waiting.resize(qMin<qsizetype>(waiting.size(), complete.isEmpty() ? SHOWN_CAPTIONS : 1));
    QList<Block> shown = waiting + complete;
    std::sort(shown.begin(), shown.end(), [](const Block& a, const Block& b) { return a.index > b.index; });
    return shown;
}

QFont CaptionOverlay::captionFont() const
{
    double share = 0.04;
    switch (SettingsManager::instance()->captionSize()) {
        case CaptionSize::Normal: break;
        case CaptionSize::Small: share = 0.032; break;
        case CaptionSize::Large: share = 0.05; break;
    }
    QFont font = this->font();
    font.setPixelSize(qMax(10, qRound(height() * share)));
    font.setWeight(QFont::DemiBold);
    return font;
}

int CaptionOverlay::drawBlock(QPainter& painter, const QList<Paragraph>& paragraphs, int bottom) const
{
    const int padding = painter.fontMetrics().height() / 4;
    const int lineWidth = qRound(width() * 0.9) - 4 * padding;

    std::list<QTextLayout> layouts;
    QSize size;
    for (const Paragraph& paragraph : paragraphs) {
        const QSize bounds = layOut(layouts.emplace_back(paragraph.text, painter.font()), lineWidth);
        size = QSize(qMax(size.width(), bounds.width()), size.height() + bounds.height());
    }
    const QRect block((width() - size.width()) / 2 - 2 * padding, bottom - size.height() - 2 * padding,
                      size.width() + 4 * padding, size.height() + 2 * padding);

    painter.setPen(Qt::NoPen);
    painter.setBrush(SettingsManager::instance()->captionBackground());
    painter.drawRoundedRect(block, padding, padding);

    QPointF position((width() - lineWidth) / 2, block.top() + padding);
    auto layout = layouts.cbegin();
    for (const Paragraph& paragraph : paragraphs) {
        QList<QTextLayout::FormatRange> formats;
        if (paragraph.certain >= 0) {
            QColor faint = paragraph.color;
            faint.setAlphaF(faint.alphaF() * 0.6);
            QTextCharFormat format;
            format.setForeground(faint);
            formats.append({paragraph.certain, int(paragraph.text.size()) - paragraph.certain, format});
        }
        painter.setPen(paragraph.color);
        layout->draw(&painter, position, formats);
        position.ry() += qCeil(layout->boundingRect().height());
        ++layout;
    }
    return block.top() - padding;
}

void CaptionOverlay::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    int bottom = height() - m_bottomMargin - height() / 30;

    if (!m_status.isEmpty()) {
        QFont font = this->font();
        font.setPixelSize(qBound(10, height() / 28, 16));
        painter.setFont(font);
        bottom = drawBlock(painter, {{m_status, QColor("#dedee3")}}, bottom);
    }

    painter.setFont(captionFont());
    bool isFirst = true;
    QJsonArray traced;
    for (const Block& block : shownCaptions()) {
        if (!isFirst && bottom < height() / 2) break;  // Leave most of the picture free
        isFirst = false;
        bottom = drawBlock(painter, block.text, bottom);
        if (!CaptionTrace::isOn()) continue;
        const Caption& caption = m_captions[block.index];
        QJsonArray lines;
        for (const Paragraph& paragraph : block.text) lines.append(paragraph.text);
        traced.prepend(QJsonObject{{"id", caption.id}, {"lines", lines}, {"finished", caption.finished},
                                   {"speaker", caption.speaker}});
    }
    if (traced == m_traced) return;
    m_traced = traced;
    CaptionTrace::write("shown", {{"captions", traced}});
}

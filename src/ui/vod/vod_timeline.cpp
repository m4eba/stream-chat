#include "vod_timeline.h"
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include "core/vod_text.h"
#include "vod/storyboards.h"

// Its own window, as it can be larger than the bar's
class VodTimeline::Preview : public QWidget {
public:
    explicit Preview(QWidget* parent)
        : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint)
    {
        setObjectName("vodTimelinePreview");
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
    }

    void showPicture(const QImage& picture, bool isMissing, const QString& text, const QPoint& above)
    {
        m_picture = picture;
        m_text = text;
        resize(isMissing ? QSize(72, 24) : QSize(WIDTH, WIDTH * 9 / 16));
        QPoint corner = above - QPoint(width() / 2, height() + 6);
        // Its own screen is the one where it was last shown, but the player may have been moved since then
        const QScreen* screen = QGuiApplication::screenAt(above);
        const QRect area = (screen ? screen : parentWidget()->screen())->availableGeometry();
        corner.setX(qBound(area.left(), corner.x(), qMax(area.left(), area.right() - width())));
        if (corner.y() < area.top()) corner.setY(above.y() + 26);
        move(corner);
        show();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath shape;
        shape.addRoundedRect(rect(), 6, 6);
        painter.setClipPath(shape);
        painter.fillRect(rect(), QColor("#18181b"));
        if (!m_picture.isNull()) painter.drawImage(rect(), m_picture);

        QFont font = this->font();
        font.setPixelSize(12);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        const int textWidth = painter.fontMetrics().horizontalAdvance(m_text) + 12;
        const QRect label((width() - textWidth) / 2, height() - 22, textWidth, 18);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 180));
        painter.drawRoundedRect(label, 4, 4);
        painter.setPen(Qt::white);
        painter.drawText(label, Qt::AlignCenter, m_text);
    }

private:
    static constexpr int WIDTH = 220;
    QImage m_picture;
    QString m_text;
};

VodTimeline::VodTimeline(QWidget* parent)
    : QWidget(parent)
    , m_preview(new Preview(this))
{
    setObjectName("vodTimeline");
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(Storyboards::instance(), &Storyboards::loaded, this, [this](PlatformType platform, const QString& id) {
        if (m_hovered >= 0 && platform == m_vod.platform && id == m_vod.id) showPreview();
    });
}

VodTimeline::~VodTimeline() = default;

void VodTimeline::setVod(const Vod& vod)
{
    m_vod = vod;
    update();
}

void VodTimeline::setPosition(double seconds)
{
    m_position = seconds;
    update();
}

double VodTimeline::timeAt(int x) const
{
    return duration() * qBound(0.0, double(x - MARGIN) / qMax(1, width() - 2 * MARGIN), 1.0);
}

int VodTimeline::xAt(double seconds) const
{
    const double share = duration() > 0 ? qBound(0.0, seconds / duration(), 1.0) : 0;
    return MARGIN + qRound(share * (width() - 2 * MARGIN));
}

void VodTimeline::showPreview()
{
    m_preview->showPicture(Storyboards::instance()->picture(m_vod, m_hovered), Storyboards::instance()->isMissing(m_vod),
                           durationText(m_hovered), mapToGlobal(QPoint(xAt(m_hovered), 0)));
}

void VodTimeline::mouseMoveEvent(QMouseEvent* event)
{
    if (duration() <= 0) return;
    m_hovered = timeAt(event->pos().x());
    showPreview();
    update();
}

void VodTimeline::mousePressEvent(QMouseEvent* event)
{
    m_isPressed = event->button() == Qt::LeftButton;
    event->accept();
}

void VodTimeline::mouseReleaseEvent(QMouseEvent* event)
{
    event->accept();
    if (event->button() != Qt::LeftButton || !std::exchange(m_isPressed, false) || duration() <= 0) return;
    emit clicked(timeAt(event->pos().x()));
}

void VodTimeline::leaveEvent(QEvent*)
{
    m_hovered = -1;
    m_isPressed = false;
    m_preview->hide();
    update();
}

void VodTimeline::hideEvent(QHideEvent*)
{
    leaveEvent(nullptr);
}

void VodTimeline::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const int thickness = m_hovered >= 0 ? 6 : 4;
    QRectF bar(MARGIN, (height() - thickness) / 2.0, width() - 2 * MARGIN, thickness);
    const auto fillUntil = [&](double seconds, const QColor& color) {
        painter.setBrush(color);
        QRectF part = bar;
        part.setRight(xAt(seconds));
        painter.drawRoundedRect(part, thickness / 2.0, thickness / 2.0);
    };
    painter.setBrush(QColor(255, 255, 255, 70));
    painter.drawRoundedRect(bar, thickness / 2.0, thickness / 2.0);
    if (m_hovered >= 0) fillUntil(m_hovered, QColor(255, 255, 255, 90));
    if (m_position < 0) return;
    fillUntil(m_position, QColor("#9147ff"));
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPointF(xAt(m_position), height() / 2.0), 5, 5);
}

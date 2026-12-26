#include "input_translation_switcher.h"
#include "input_translation.h"
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

InputTranslationSwitcher::InputTranslationSwitcher(QWidget* area, QWidget* window)
    : QFrame(window)
    , m_area(area)
{
    setObjectName("inputTranslationSwitcher");
    setCursor(Qt::OpenHandCursor);
    setFixedWidth(300);
    setStyleSheet(
        "#inputTranslationSwitcher { background-color: #ffe066; border-radius: 10px; }"
        "QLabel { color: #18181b; background: transparent; }"
        "QPushButton { background-color: rgba(0, 0, 0, 0.12); color: #18181b; border: none; border-radius: 6px; "
        "font-size: 18px; font-weight: 700; padding: 0 0 2px 0; }"
        "QPushButton:hover { background-color: rgba(0, 0, 0, 0.25); }");

    auto button = [this](const QString& text, const QString& name, int by) {
        auto* result = new QPushButton(text, this);
        result->setObjectName(name);
        result->setFixedSize(30, 30);
        result->setCursor(Qt::PointingHandCursor);
        result->setFocusPolicy(Qt::NoFocus);
        result->setToolTip(by < 0 ? "Ctrl+Alt+Left" : "Ctrl+Alt+Right");
        connect(result, &QPushButton::clicked, this, [this, by] { step(by); });
        connect(new QShortcut(by < 0 ? QKeySequence("Ctrl+Alt+Left") : QKeySequence("Ctrl+Alt+Right"), this),
                &QShortcut::activated, this, [this, by] { step(by); });
        return result;
    };
    m_name = new QLabel(this);
    m_name->setAlignment(Qt::AlignCenter);
    m_name->setStyleSheet("font-size: 13px; font-weight: 700;");
    m_description = new QLabel(this);
    m_description->setAlignment(Qt::AlignCenter);
    m_description->setWordWrap(true);
    m_description->setStyleSheet("font-size: 11px;");
    auto* texts = new QVBoxLayout();
    texts->setSpacing(2);
    texts->addWidget(m_name);
    texts->addWidget(m_description);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(8, 8, 8, 8);
    row->addWidget(button(QString::fromUtf8("‹"), "previousLayout", -1));
    row->addLayout(texts, 1);
    row->addWidget(button(QString::fromUtf8("›"), "nextLayout", 1));

    connect(InputTranslationLayout::instance(), &InputTranslationLayout::changed, this,
            &InputTranslationSwitcher::updateText);
    m_area->installEventFilter(this);
    updateText();
}

void InputTranslationSwitcher::step(int by)
{
    auto* layout = InputTranslationLayout::instance();
    constexpr int COUNT = InputTranslationLayout::COUNT;
    layout->setKind(static_cast<InputTranslationLayout::Kind>((layout->kind() + by + COUNT) % COUNT));
}

void InputTranslationSwitcher::updateText()
{
    const auto kind = InputTranslationLayout::instance()->kind();
    m_name->setText(QString("%1/%2  %3").arg(kind + 1).arg(InputTranslationLayout::COUNT)
                        .arg(InputTranslationLayout::name(kind)));
    m_description->setText(InputTranslationLayout::description(kind));
    setFixedHeight(layout()->totalHeightForWidth(width()));
    place();
}

void InputTranslationSwitcher::place()
{
    const QRect inside = parentWidget()->rect().adjusted(0, 0, -width(), -height());
    QPoint position = pos();
    if (!m_isMoved) position = m_area->mapTo(parentWidget(), QPoint(m_area->width() - width() - 24, 40));
    move(qBound(0, position.x(), qMax(0, inside.right())), qBound(0, position.y(), qMax(0, inside.bottom())));
    raise();
}

bool InputTranslationSwitcher::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize || event->type() == QEvent::Move) place();
    return QFrame::eventFilter(watched, event);
}

void InputTranslationSwitcher::mousePressEvent(QMouseEvent* event)
{
    m_dragStart = event->position().toPoint();
}

void InputTranslationSwitcher::mouseMoveEvent(QMouseEvent* event)
{
    if (!event->buttons().testFlag(Qt::LeftButton)) return;
    m_isMoved = true;
    move(mapToParent(event->position().toPoint() - m_dragStart));
    place();
}

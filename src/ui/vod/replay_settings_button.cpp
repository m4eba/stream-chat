#include "replay_settings_button.h"
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QScreen>
#include <QVBoxLayout>
#include "vod/chat_replay.h"

ReplaySettingsButton::ReplaySettingsButton(const ConnectionKey& key, QWidget* parent)
    : QPushButton(parent)
    , m_key(key)
{
    setObjectName("replaySettings");
    setFixedSize(20, 20);
    setFlat(true);
    setIcon(QIcon(":/icons/settings.svg"));
    setIconSize(QSize(14, 14));
    setCursor(Qt::PointingHandCursor);
    setToolTip("Chat replay settings");
    setStyleSheet("QPushButton { border: none; padding: 2px; border-radius: 3px; }"
                  "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }");
    connect(this, &QPushButton::clicked, this, &ReplaySettingsButton::showSettings);
}

void ReplaySettingsButton::showSettings()
{
    ChatReplay* replay = ChatReplays::instance()->replay(m_key);
    if (!replay) return;

    auto* popup = new QFrame(window(), Qt::Popup);
    popup->setObjectName("replaySettingsPopup");
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setStyleSheet("#replaySettingsPopup { background: #18181b; border: 1px solid #3f3f46; }"
                         "QLabel, QRadioButton { color: #efeff1; font-size: 12px; }");
    connect(replay, &QObject::destroyed, popup, &QWidget::close);
    auto* layout = new QVBoxLayout(popup);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(8);

    const auto addSource = [&](const QString& name, const QString& text, const QString& hint, ReplaySource source) {
        auto* choice = new QRadioButton(text, popup);
        choice->setObjectName(name);
        choice->setToolTip(hint);
        choice->setChecked(replay->source() == source);
        connect(choice, &QRadioButton::toggled, replay, [replay, source](bool checked) {
            if (checked) replay->setSource(source);
        });
        layout->addWidget(choice);
    };
    layout->addWidget(new QLabel("Chat messages from", popup));
    const QString platform = m_key.platform == PlatformType::Kick ? "Kick" : "Twitch";
    addSource("replayFromPlatform", platform + "'s chat replay", "Messages that were deleted are missing",
              ReplaySource::Platform);
    addSource("replayFromLogs", "Local logs", "What this app wrote down while the chat was open",
              ReplaySource::LocalLogs);

    auto* offset = new QDoubleSpinBox(popup);
    offset->setObjectName("replayOffset");
    offset->setRange(-3600, 3600);
    offset->setDecimals(1);
    offset->setSingleStep(0.5);
    offset->setSuffix(" s");
    offset->setKeyboardTracking(false);
    offset->setValue(replay->offset());
    offset->setToolTip("If messages appear before what they are about, enter a positive number");
    connect(offset, &QDoubleSpinBox::valueChanged, replay, &ChatReplay::setOffset);
    auto* row = new QHBoxLayout();
    row->addWidget(new QLabel("Show messages later by", popup));
    row->addWidget(offset);
    layout->addLayout(row);

    popup->adjustSize();
    QPoint corner = mapToGlobal(QPoint(width() - popup->width(), height() + 2));
    const QRect area = screen()->availableGeometry();
    corner.setX(qBound(area.left(), corner.x(), qMax(area.left(), area.right() - popup->width())));
    popup->move(corner);
    popup->show();
}

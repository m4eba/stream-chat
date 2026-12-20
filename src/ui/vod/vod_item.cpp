#include "vod_item.h"
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>
#include "core/vod_text.h"
#include "ui/elided_label.h"
#include "vod_thumbnail.h"
#include "vod_timeline.h"

VodItem::VodItem(const Vod& vod, bool isTile, QWidget* parent)
    : QFrame(parent)
{
    setObjectName("vodItem");
    setStyleSheet("#vodItem { background: transparent; border-radius: 8px; } #vodItem:hover { background: #26262c; }"
                  "QLabel { background: transparent; }");
    auto* layout = new QBoxLayout(isTile ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(isTile ? 4 : 12);

    const QSize size = isTile ? QSize(240, 135) : QSize(192, 108);
    auto* thumbnail = new VodThumbnail(vod, size);
    connect(thumbnail, &VodThumbnail::clicked, this, [this, vod](double seconds) { emit playRequested(vod, seconds); });
    layout->addWidget(thumbnail, 0, Qt::AlignTop);

    auto* info = new QVBoxLayout();
    info->setSpacing(isTile ? 1 : 4);
    auto* title = new ElidedLabel(vod.title);
    title->setObjectName("vodTitle");
    title->setTextFormat(Qt::PlainText);
    title->setToolTip(vod.title.toHtmlEscaped());
    title->setStyleSheet("color: #efeff1; font-size: 13px; font-weight: 600;");
    info->addWidget(title);
    auto* details = new ElidedLabel(vodDetailsText(vod));
    details->setObjectName("vodDetails");
    details->setTextFormat(Qt::PlainText);
    details->setStyleSheet("color: #adadb8; font-size: 12px;");
    info->addWidget(details);

    if (isTile) {
        title->setFixedWidth(size.width());
        details->setFixedWidth(size.width());
    } else {
        info->addStretch();
        auto* timeline = new VodTimeline();
        timeline->setVod(vod);
        connect(timeline, &VodTimeline::clicked, this, [this, vod](double seconds) { emit playRequested(vod, seconds); });
        auto* play = new QPushButton(QIcon(":/icons/play.svg"), "From the beginning");
        play->setObjectName("vodPlay");
        play->setCursor(Qt::PointingHandCursor);
        play->setStyleSheet("QPushButton { color: #efeff1; background: #3a3a41; border: none; border-radius: 4px;"
                            " padding: 4px 10px; font-size: 12px; } QPushButton:hover { background: #9147ff; }");
        connect(play, &QPushButton::clicked, this, [this, vod] { emit playRequested(vod, 0); });
        info->addWidget(timeline);
        info->addWidget(play, 0, Qt::AlignLeft);
    }
    layout->addLayout(info, 1);
}

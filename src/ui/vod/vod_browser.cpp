#include "vod_browser.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include "services/settings_manager.h"
#include "ui/flow_layout.h"
#include "vod/vod_list_session.h"
#include "vod_item.h"
#ifdef HAVE_MULTIMEDIA
#include "ui/player/stream_player_window.h"
#endif

namespace {

QPushButton* addButton(QHBoxLayout* layout, const QString& name, const QString& icon, const QString& hint)
{
    const QPixmap picture = QIcon(":/icons/" + icon + ".svg").pixmap(16, 16);
    QPixmap faded(picture.size());
    faded.setDevicePixelRatio(picture.devicePixelRatio());
    faded.fill(Qt::transparent);
    QPainter painter(&faded);
    painter.setOpacity(0.3);
    painter.drawPixmap(0, 0, picture);
    painter.end();
    QIcon stateIcon(picture);
    stateIcon.addPixmap(faded, QIcon::Disabled);
    auto* button = new QPushButton(stateIcon, {});
    button->setObjectName(name);
    button->setToolTip(hint);
    button->setFixedSize(28, 28);
    button->setCursor(Qt::PointingHandCursor);
    layout->addWidget(button);
    return button;
}

}  // namespace

VodBrowser::VodBrowser(const ConnectionKey& channel, const QString& channelName, QWidget* parent)
    : PaneView(parent)
    , m_session(VodListSession::get({channel.platform, channel.channelId}))
{
    setObjectName("vodBrowser");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("#vodBrowser, #vodList { background: #18181b; } QLabel { color: #adadb8; font-size: 12px; }"
                  "QPushButton { background: transparent; border: none; border-radius: 4px; }"
                  "QPushButton:hover { background: rgba(255, 255, 255, 0.1); }"
                  "QPushButton:checked { background: #3a3a41; }");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(12, 6, 8, 6);
    bar->setSpacing(4);
    m_previousButton = addButton(bar, "vodPreviousPage", "chevron-left", "Newer VODs");
    m_range = new QLabel();
    m_range->setObjectName("vodRange");
    bar->addWidget(m_range);
    m_nextButton = addButton(bar, "vodNextPage", "chevron-right", "Older VODs");
    bar->addStretch();
    m_refreshButton = addButton(bar, "vodRefresh", "refresh", "Look for new VODs");
    m_gridButton = addButton(bar, "vodGrid", "grid", "Show only pictures and titles");
    m_rowsButton = addButton(bar, "vodRows", "rows", "Show one VOD per row, with a timeline");
    layout->addLayout(bar);

    m_status = new QLabel();
    m_status->setObjectName("vodStatus");
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    m_status->setMargin(12);
    layout->addWidget(m_status);

    m_scrollArea = new QScrollArea();
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setStyleSheet("QScrollArea { background: #18181b; }");
    layout->addWidget(m_scrollArea, 1);

    for (auto* button : {m_gridButton, m_rowsButton}) {
        button->setCheckable(true);
        button->setAutoExclusive(true);
        connect(button, &QPushButton::clicked, this, [this, isGrid = button == m_gridButton] {
            SettingsManager::instance()->setShowsVodGrid(isGrid);
            showItems();
        });
    }
    (SettingsManager::instance()->showsVodGrid() ? m_gridButton : m_rowsButton)->setChecked(true);
    connect(m_previousButton, &QPushButton::clicked, this, [this] { showPage(m_session->page - 1); });
    connect(m_nextButton, &QPushButton::clicked, this, [this] { showPage(m_session->page + 1); });
    connect(m_refreshButton, &QPushButton::clicked, m_session.get(), &VodListSession::refresh);

    const int position = m_session->scrollPosition;
    m_session->open(channelName);
    showItems();
    connect(m_session.get(), &VodListSession::changed, this, &VodBrowser::showItems);
    // The items get their size later
    QTimer::singleShot(0, this, [this, position] {
        m_scrollArea->verticalScrollBar()->setValue(position);
        connect(m_scrollArea->verticalScrollBar(), &QScrollBar::valueChanged, m_session.get(),
                [session = m_session.get()](int position) { session->scrollPosition = position; });
    });
}

void VodBrowser::showPage(int page)
{
    m_session->page = qMax(0, page);
    const bool isLoaded = (page + 1) * PAGE_SIZE <= m_session->vods().size() || m_session->isComplete();
    if (isLoaded) showItems();
    else m_session->loadMore();
}

void VodBrowser::showItems()
{
    const QList<Vod>& all = m_session->vods();
    const bool isLoading = m_session->isLoading();
    if (!isLoading) m_session->page = qMin(m_session->page, qMax(0, int(all.size() - 1) / PAGE_SIZE));
    const bool isGrid = m_gridButton->isChecked();
    const int first = m_session->page * PAGE_SIZE;
    const QList<Vod> vods = all.mid(first, PAGE_SIZE);

    m_status->setText(isLoading ? "Loading VODs..." : !m_session->error().isEmpty() ? m_session->error()
                      : all.isEmpty() ? "This channel has no VODs" : "");
    m_status->setVisible(!m_status->text().isEmpty());

    auto* list = new QWidget();
    list->setObjectName("vodList");
    QLayout* layout = isGrid ? static_cast<QLayout*>(new FlowLayout(list, 10, 4, 8)) : new QVBoxLayout(list);
    if (!isGrid) layout->setSpacing(4);
    for (const Vod& vod : vods) {
        auto* item = new VodItem(vod, isGrid);
        connect(item, &VodItem::playRequested, this, &VodBrowser::play);
        layout->addWidget(item);
    }
    if (!isGrid) static_cast<QVBoxLayout*>(layout)->addStretch();
    m_scrollArea->setWidget(list);  // Deletes the previous one
    m_scrollArea->verticalScrollBar()->setValue(0);

    m_range->setText(vods.isEmpty() ? "" : QString::fromUtf8("%1–%2 of %3").arg(first + 1).arg(first + vods.size())
                                               .arg(m_session->total()));
    m_previousButton->setEnabled(m_session->page > 0 && !isLoading);
    m_nextButton->setEnabled(!isLoading && (first + PAGE_SIZE < all.size() || !m_session->isComplete()));
    m_refreshButton->setEnabled(!isLoading);
}

void VodBrowser::play(const Vod& vod, double seconds)
{
#ifdef HAVE_MULTIMEDIA
    StreamPlayerManager::instance()->openVod(vod, seconds);
#else
    Q_UNUSED(vod)
    Q_UNUSED(seconds)
#endif
}

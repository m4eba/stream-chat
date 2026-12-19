#include "vod_browser.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include "services/settings_manager.h"
#include "ui/flow_layout.h"
#include "vod/vod_api.h"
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

QHash<ChannelKey, VodBrowser::State> VodBrowser::s_states;

VodBrowser::VodBrowser(const ChannelKey& channel, const QString& channelName, QWidget* parent)
    : QWidget(parent)
    , m_channel(channel)
    , m_channelName(channelName)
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
    connect(m_previousButton, &QPushButton::clicked, this, [this] { showPage(m_state.page - 1); });
    connect(m_nextButton, &QPushButton::clicked, this, [this] { showPage(m_state.page + 1); });
    connect(m_refreshButton, &QPushButton::clicked, this, &VodBrowser::refresh);
    connect(m_scrollArea->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int position) {
        m_state.scrollPosition = position;
        if (!m_isLoading) s_states.insert(m_channel, m_state);
    });

    m_state = s_states.value(m_channel);
    if (!m_state.time.isValid() || m_state.time.secsTo(QDateTime::currentDateTime()) > KEPT_SECONDS) {
        refresh();
        return;
    }
    showStatus({});
    const int position = m_state.scrollPosition;
    showItems();
    QTimer::singleShot(0, this, [this, position] { m_scrollArea->verticalScrollBar()->setValue(position); });
}

void VodBrowser::refresh()
{
    if (m_isLoading) return;
    m_state = {};
    m_state.time = QDateTime::currentDateTime();
    load();
}

void VodBrowser::load()
{
    m_isLoading = true;
    showStatus("Loading VODs...");
    showItems();
    VodApi::list(m_channel, m_channelName, m_state.next, this, [this](const VodList& list) { onLoaded(list); });
}

void VodBrowser::onLoaded(const VodList& list)
{
    m_isLoading = false;
    if (list.error.isEmpty()) m_state.next = list.next;
    if (list.total >= 0) m_state.total = list.total;
    for (const Vod& vod : list.vods) {
        const bool isKnown = std::any_of(m_state.vods.cbegin(), m_state.vods.cend(),
                                         [&](const Vod& known) { return known.id == vod.id; });
        if (!isKnown) m_state.vods.append(vod);
    }
    const int lastPage = qMax(0, int(m_state.vods.size() - 1) / PAGE_SIZE);
    m_state.page = qMin(m_state.page, lastPage);
    showStatus(!list.error.isEmpty() ? list.error : m_state.vods.isEmpty() ? "This channel has no VODs" : "");
    showItems();
}

void VodBrowser::showPage(int page)
{
    m_state.page = qMax(0, page);
    const bool isLoaded = (m_state.page + 1) * PAGE_SIZE <= m_state.vods.size() || m_state.next.isEmpty();
    if (!isLoaded) return load();
    showStatus({});
    showItems();
}

void VodBrowser::showItems()
{
    const bool isGrid = m_gridButton->isChecked();
    const int first = m_state.page * PAGE_SIZE;
    const QList<Vod> vods = m_state.vods.mid(first, PAGE_SIZE);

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

    const int total = qMax(m_state.total, int(m_state.vods.size()));
    m_range->setText(vods.isEmpty() ? "" : QString::fromUtf8("%1–%2 of %3").arg(first + 1).arg(first + vods.size())
                                               .arg(m_state.next.isEmpty() ? int(m_state.vods.size()) : total));
    m_previousButton->setEnabled(m_state.page > 0 && !m_isLoading);
    m_nextButton->setEnabled(!m_isLoading && (first + PAGE_SIZE < m_state.vods.size() || !m_state.next.isEmpty()));
    m_refreshButton->setEnabled(!m_isLoading);
    if (!m_isLoading && !m_state.vods.isEmpty()) s_states.insert(m_channel, m_state);
}

void VodBrowser::showStatus(const QString& text)
{
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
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

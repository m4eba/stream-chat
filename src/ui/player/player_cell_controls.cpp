#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "caption_overlay.h"
#include "captions/caption_service.h"
#include "player/mpv_widget.h"
#include "player/stream_player.h"
#include "services/settings_manager.h"
#include "services/channel_store.h"
#include "core/viewer_count.h"
#include "ui/app_menu.h"
#include "ui/elided_label.h"
#include "ui/full_screen.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QStyle>
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDataStream>
#include <QMimeData>
#include <QIcon>
#include <QMenu>

void PlayerCellWidget::updateStreamInfo()
{
    if (m_vod) return updateVodInfo();
    const auto* stream = ChannelStore::instance()->channel({m_platform, m_channel.id()});
    const bool live = stream && stream->isLive;
    m_viewersLabel->setVisible(live);
    m_streamTitleLabel->setVisible(live && !stream->streamTitle.isEmpty());
    if (!live) return;
    m_viewersLabel->setText(formatViewerCount(stream->viewerCount) + " viewers");
    m_streamTitleLabel->setText(stream->streamTitle);
}

void PlayerCellWidget::setupUi()
{
    setMinimumSize(160, 90);
    setAttribute(Qt::WA_Hover);
    setMouseTracking(true);
    setAcceptDrops(true); // Accept drops and forward to parent window

    // Main layout
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Video widget fills the cell
    layout->addWidget(m_videoWidget);
    m_player->setVolume(0.5f);

    // Controls overlay - child widget positioned over video
    m_controlsOverlay = new QWidget(this);
    m_controlsOverlay->setObjectName("controlsOverlay");
    m_controlsOverlay->setStyleSheet(R"(
        #controlsOverlay {
            background: transparent;
        }
        #topBar {
            background-color: rgba(0, 0, 0, 180);
        }
        #bottomBar, #vodBar {
            background-color: rgba(0, 0, 0, 180);
        }
        QLabel {
            color: white;
            font-weight: bold;
        }
        #volumeBox, #rightControls, QSlider {
            background: transparent;
        }
        QSlider::groove:horizontal {
            background: rgba(255,255,255,100);
            height: 4px;
            border-radius: 2px;
        }
        QSlider::handle:horizontal {
            background: white;
            width: 12px;
            margin: -4px 0;
            border-radius: 6px;
        }
        QSlider::sub-page:horizontal {
            background: #9147ff;
            border-radius: 2px;
        }
    )");

    QVBoxLayout* overlayLayout = new QVBoxLayout(m_controlsOverlay);
    overlayLayout->setContentsMargins(0, 0, 0, 0);
    overlayLayout->setSpacing(0);

    // Top bar
    QWidget* topBar = new QWidget();
    topBar->setObjectName("topBar");
    topBar->setFixedHeight(TOP_BAR_HEIGHT);
    QHBoxLayout* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(CORNER_MARGIN, 4, CORNER_MARGIN, 4);
    topLayout->setSpacing(CORNER_MARGIN);

    m_channelLabel = new QLabel(m_channel.displayName());
    m_channelLabel->setObjectName("playerChannelLabel");
    m_channelLabel->setCursor(Qt::OpenHandCursor);
    m_channelLabel->installEventFilter(this);  // For drag initiation

    m_viewersLabel = new QLabel();
    m_viewersLabel->setObjectName("playerViewers");
    m_viewersLabel->setStyleSheet("color: #ff6b6b; font-size: 12px;");

    m_streamTitleLabel = new ElidedLabel();
    m_streamTitleLabel->setObjectName("playerStreamTitle");
    m_streamTitleLabel->setTextFormat(Qt::PlainText);
    m_streamTitleLabel->setStyleSheet("color: #dedee3; font-size: 12px; font-weight: normal;");

    QHBoxLayout* nameLayout = new QHBoxLayout();
    nameLayout->setSpacing(8);
    nameLayout->addWidget(m_channelLabel);
    nameLayout->addWidget(m_viewersLabel);
    nameLayout->addStretch();
    QVBoxLayout* infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(1);
    infoLayout->addLayout(nameLayout);
    infoLayout->addWidget(m_streamTitleLabel);
    topLayout->addLayout(infoLayout, 1);

    // Keeps the title from running under the persistent mute indicator
    m_muteIndicatorSpace = new QWidget();
    m_muteIndicatorSpace->setFixedWidth(MUTE_INDICATOR_SIZE);
    m_muteIndicatorSpace->hide();
    topLayout->addWidget(m_muteIndicatorSpace);

    m_closeButton = new QPushButton();
    m_closeButton->setObjectName("closeButton");
    m_closeButton->setToolTip("Close stream");
    m_closeButton->setFixedSize(28, 28);
    m_closeButton->setIcon(QIcon(":/icons/close.svg"));
    m_closeButton->setIconSize(QSize(16, 16));
    m_closeButton->setAutoFillBackground(true);
    m_closeButton->setStyleSheet(
        "QPushButton { background-color: rgba(100, 100, 100, 0.6); border: none; border-radius: 4px; }"
        "QPushButton:hover { background-color: rgba(204, 0, 0, 0.8); }"
    );
    topLayout->addWidget(m_closeButton);

    overlayLayout->addWidget(topBar);

    // Center area (loading/error) - transparent so video shows through
    QWidget* centerWidget = new QWidget();
    centerWidget->setAttribute(Qt::WA_TranslucentBackground);
    centerWidget->setAttribute(Qt::WA_TransparentForMouseEvents);  // It has no controls
    centerWidget->setStyleSheet("background: transparent;");
    QVBoxLayout* centerLayout = new QVBoxLayout(centerWidget);
    centerLayout->setAlignment(Qt::AlignCenter);

    m_loadingLabel = new QLabel("Loading...");
    m_loadingLabel->setObjectName("playerLoading");
    m_loadingLabel->setAlignment(Qt::AlignCenter);
    m_loadingLabel->setStyleSheet("font-size: 16px; background: transparent;");
    centerLayout->addWidget(m_loadingLabel);

    // Outside the overlay, so it is also visible while the controls are hidden
    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName("playerError");
    m_errorLabel->setStyleSheet(
        "QLabel { color: #efeff1; background-color: rgba(14, 14, 16, 220); border-radius: 8px;"
        " padding: 8px 14px; font-size: 18px; font-weight: bold; }");
    m_errorLabel->hide();

    overlayLayout->addWidget(centerWidget, 1);

    // Bottom bar
    QWidget* bottomBar = new QWidget();
    bottomBar->setObjectName("bottomBar");
    bottomBar->setFixedHeight(BOTTOM_BAR_HEIGHT);
    QHBoxLayout* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(8, 4, 8, 8);
    bottomLayout->setSpacing(8);

    // Play/Pause button
    m_playPauseButton = new QPushButton();
    m_playPauseButton->setObjectName("playPauseButton");
    m_playPauseButton->setToolTip("Pause");
    m_playPauseButton->setFixedSize(32, 32);
    m_playPauseButton->setIcon(QIcon(":/icons/pause.svg"));
    m_playPauseButton->setIconSize(QSize(20, 20));
    m_playPauseButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    bottomLayout->addWidget(m_playPauseButton);

    // Small volume mute button - individual mute without affecting auto-mute group
    m_volumeMuteButton = new QPushButton();
    m_volumeMuteButton->setObjectName("volumeMuteButton");
    m_volumeMuteButton->setToolTip("Mute/unmute (without affecting other streams)");
    m_volumeMuteButton->setFixedSize(28, 28);
    m_volumeMuteButton->setIcon(QIcon(":/icons/volume-high.svg"));
    m_volumeMuteButton->setIconSize(QSize(18, 18));
    m_volumeMuteButton->setAutoFillBackground(true);
    m_volumeMuteButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    // Volume slider
    m_volumeSlider = new QSlider(Qt::Horizontal);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(50);
    m_volumeSlider->setMinimumWidth(40);
    m_volumeSlider->setMaximumWidth(80);

    // In small players the slider only shows while the mouse is here
    m_volumeBox = new QWidget();
    m_volumeBox->setObjectName("volumeBox");
    m_volumeBox->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    m_volumeBox->installEventFilter(this);
    QHBoxLayout* volumeLayout = new QHBoxLayout(m_volumeBox);
    volumeLayout->setContentsMargins(0, 0, 0, 0);
    volumeLayout->setSpacing(8);
    volumeLayout->addWidget(m_volumeMuteButton);
    volumeLayout->addWidget(m_volumeSlider);
    bottomLayout->addWidget(m_volumeBox);

    bottomLayout->addStretch();

    m_rightControls = new QWidget();
    m_rightControls->setObjectName("rightControls");
    QHBoxLayout* rightLayout = new QHBoxLayout(m_rightControls);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);
    bottomLayout->addWidget(m_rightControls);

    if (m_vod) addChatButton(rightLayout);
    addCaptionButton(rightLayout);
    addSettingsButton(rightLayout);

    m_fullScreenButton = new QPushButton();
    m_fullScreenButton->setObjectName("fullScreenButton");
    m_fullScreenButton->setToolTip("Full screen (F11)");
    m_fullScreenButton->setFixedSize(28, 28);
    m_fullScreenButton->setIcon(QIcon(":/icons/fullscreen.svg"));
    m_fullScreenButton->setIconSize(QSize(18, 18));
    m_fullScreenButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    connect(m_fullScreenButton, &QPushButton::clicked, this, [this] { FullScreen::toggle(window()); });
    rightLayout->addWidget(m_fullScreenButton);

    overlayLayout->addWidget(bottomBar);

    m_captions = new CaptionOverlay(m_platform, m_channel.name(), !m_vod, this);
    m_captions->stackUnder(m_controlsOverlay);
    setCaptionMode(SettingsManager::instance()->captionMode());

    // Stack video widget at bottom, overlay on top
    m_videoWidget->stackUnder(m_captions);
    // Initially hide controls
    m_controlsOverlay->hide();

    // Persistent mute indicator - child widget, always visible when muted
    m_persistentMuteIndicator = new QPushButton(this);
    m_persistentMuteIndicator->setObjectName("persistentMuteIndicator");
    m_persistentMuteIndicator->setText("");
    m_persistentMuteIndicator->setIcon(QIcon(":/icons/volume-mute.svg"));
    m_persistentMuteIndicator->setIconSize(QSize(20, 20));
    m_persistentMuteIndicator->setFixedSize(MUTE_INDICATOR_SIZE, MUTE_INDICATOR_SIZE);
    m_persistentMuteIndicator->setCursor(Qt::PointingHandCursor);
    m_persistentMuteIndicator->setStyleSheet(
        "QPushButton { background-color: rgba(204, 0, 0, 0.8); border: none; border-radius: 18px; }"
        "QPushButton:hover { background-color: #9147ff; }"
    );
    m_persistentMuteIndicator->hide(); // Hidden by default (starts unmuted)
    m_persistentMuteIndicator->raise();
    updateMuteIndicatorToolTip();

    m_hideControlsTimer->setSingleShot(true);

    // Create drop zone overlay (hidden by default)
    m_dropZoneOverlay = new QWidget(this);
    m_dropZoneOverlay->setObjectName("dropZoneOverlay");
    m_dropZoneOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropZoneOverlay->hide();

    // Semi-transparent background
    m_dropZoneOverlay->setStyleSheet("background-color: rgba(0, 0, 0, 100);");

    auto createDropZone = [this](const QString& text) -> QWidget* {
        QWidget* zone = new QWidget(m_dropZoneOverlay);
        zone->setAttribute(Qt::WA_TransparentForMouseEvents);
        QVBoxLayout* layout = new QVBoxLayout(zone);
        layout->setContentsMargins(4, 4, 4, 4);
        QLabel* label = new QLabel(text);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet("color: white; font-weight: bold; font-size: 11px; background: transparent; border: none;");
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(label);
        return zone;
    };

    // Replace zone (center)
    m_dropZoneReplace = createDropZone("Replace");

    // Right zone
    m_dropZoneRight = createDropZone("→");

    // Bottom zone
    m_dropZoneBottom = createDropZone("↓");

    // Left zone
    m_dropZoneLeft = createDropZone("←");

    // Top zone
    m_dropZoneTop = createDropZone("↑");
}

void PlayerCellWidget::addCaptionButton(QHBoxLayout* layout)
{
    m_captionButton = new QPushButton("CC");
    m_captionButton->setObjectName("captionButton");
    m_captionButton->setToolTip("Captions");
    m_captionButton->setFixedSize(32, 24);

    auto* menu = new AppMenu(m_captionButton);
    for (const auto& [mode, text] : {std::pair{CaptionMode::Off, "No captions"},
                                     std::pair{CaptionMode::Original, "Transcribed"},
                                     std::pair{CaptionMode::Translation, "Translated"},
                                     std::pair{CaptionMode::Both, "Transcribed and translated"}}) {
        QAction* action = menu->addAction(text, this, [this, mode = mode] { setCaptionMode(mode); });
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
    }
    menu->setTitle("Captions");
    menu->setToolTipsVisible(true);
    connect(menu, &QMenu::aboutToShow, this, [menu] {
        for (QAction* action : menu->actions()) {
            const auto mode = static_cast<CaptionMode>(action->data().toInt());
            if (mode == CaptionMode::Off) continue;
            const QString problem = CaptionService::problem(mode != CaptionMode::Original);
            action->setEnabled(problem.isEmpty());
            action->setToolTip(problem.isEmpty() ? QString() : "<qt>" + problem.toHtmlEscaped() + "</qt>");  // Wraps
        }
    });
    m_captionButton->setMenu(menu);
    layout->addWidget(m_captionButton);
}

void PlayerCellWidget::setCaptionMode(CaptionMode mode)
{
    m_captions->setMode(mode);
    for (QAction* action : m_captionButton->menu()->actions())
        action->setChecked(action->data().toInt() == static_cast<int>(mode));
    m_captionButton->setStyleSheet(QString(
        "QPushButton { background-color: %1; border: none; border-radius: 4px; color: white; font-weight: bold; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.25); }"
        "QPushButton::menu-indicator { image: none; width: 0; }")
        .arg(mode == CaptionMode::Off ? "transparent" : "rgba(145, 71, 255, 0.6)"));
}

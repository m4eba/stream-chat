#include "player_cell_widget.h"
#include "core/logging.h"
#include "stream_player_window.h"
#include "caption_overlay.h"
#include "player/mpv_widget.h"
#include "player/stream_player.h"
#include "services/settings_manager.h"
#include "services/channel_store.h"
#include "core/viewer_count.h"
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
        QComboBox {
            background: rgba(0,0,0,200);
            color: white;
            border: 1px solid rgba(255,255,255,100);
            border-radius: 4px;
            padding: 2px 6px;
            min-width: 60px;
        }
        QComboBox::drop-down {
            border: none;
        }
        QComboBox::down-arrow {
            image: none;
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
    topBar->setFixedHeight(48);
    QHBoxLayout* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(8, 4, 8, 4);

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
    // Determine initial icon based on auto-mute state which defaults to unmuted for new cell usually
    // But constructor sets volume 0.5f and unmuted.
    m_volumeMuteButton->setIcon(QIcon(":/icons/volume-high.svg"));
    m_volumeMuteButton->setIconSize(QSize(18, 18));
    m_volumeMuteButton->setAutoFillBackground(true);
    m_volumeMuteButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    bottomLayout->addWidget(m_volumeMuteButton);

    // Auto-mute toggle (small) - removes this cell from auto-mute group
    m_autoMuteButton = new QPushButton();
    m_autoMuteButton->setObjectName("autoMuteButton");
    m_autoMuteButton->setToolTip("Toggle auto-mute participation (Linked)");
    m_autoMuteButton->setFixedSize(28, 28);
    m_autoMuteButton->setCheckable(true);
    m_autoMuteButton->setChecked(true);
    m_autoMuteButton->setIcon(QIcon(":/icons/link.svg"));
    m_autoMuteButton->setIconSize(QSize(16, 16));
    m_autoMuteButton->setAutoFillBackground(true);
    m_autoMuteButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:checked { background-color: rgba(145, 71, 255, 0.3); border-radius: 4px; }"
        "QPushButton:!checked { background-color: transparent; border-radius: 4px; opacity: 0.5; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
    );
    bottomLayout->addWidget(m_autoMuteButton);

    // Volume slider
    m_volumeSlider = new QSlider(Qt::Horizontal);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(50);
    m_volumeSlider->setFixedWidth(80);
    bottomLayout->addWidget(m_volumeSlider);

    bottomLayout->addStretch();

    addCaptionButton(bottomLayout);

    // Quality selector
    m_qualityCombo = new QComboBox();
    m_qualityCombo->setToolTip("Stream quality");
    bottomLayout->addWidget(m_qualityCombo);
    m_qualityCombo->hide();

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
    bottomLayout->addWidget(m_fullScreenButton);
    m_fullScreenButton->hide();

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
    m_persistentMuteIndicator->setToolTip("Click to unmute (will mute all other streams)");
    m_persistentMuteIndicator->setFixedSize(36, 36);
    m_persistentMuteIndicator->setCursor(Qt::PointingHandCursor);
    m_persistentMuteIndicator->setStyleSheet(
        "QPushButton { background-color: rgba(204, 0, 0, 0.8); border: none; border-radius: 18px; }"
        "QPushButton:hover { background-color: #9147ff; }"
    );
    m_persistentMuteIndicator->hide(); // Hidden by default (starts unmuted)
    m_persistentMuteIndicator->raise();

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

    auto* menu = new QMenu(m_captionButton);
    for (const auto& [mode, text] : {std::pair{CaptionMode::Off, "No captions"},
                                     std::pair{CaptionMode::Original, "Transcribed"},
                                     std::pair{CaptionMode::Translation, "Translated"},
                                     std::pair{CaptionMode::Both, "Transcribed and translated"}}) {
        QAction* action = menu->addAction(text, this, [this, mode = mode] { setCaptionMode(mode); });
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
    }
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

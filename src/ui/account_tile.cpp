#include "account_tile.h"
#include "account_status.h"
#include "elided_label.h"
#include "core/shared_network.h"
#include "emotes/emote_cache.h"
#include "services/account_manager.h"
#include <QApplication>
#include <QDataStream>
#include <QDrag>
#include <QIcon>
#include <QMimeData>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

AccountTileWidget::AccountTileWidget(const AccountRecord& account, QWidget* parent)
    : QWidget(parent)
    , m_accountId(account.id)
    , m_platformType(account.platform)
    , m_isDefault(account.isActive)
{
    setFixedHeight(44);
    setStyleSheet("background: transparent; border: none;");
    setCursor(Qt::OpenHandCursor);  // Indicate draggable

    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(8);

    // Avatar (with profile image support)
    m_avatarLabel = new QLabel(this);
    m_avatarLabel->setFixedSize(28, 28);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    m_avatarLabel->setStyleSheet(
        "background-color: #3f3f46; border-radius: 14px; color: #efeff1; font-weight: bold; font-size: 11px; border: none;"
    );
    m_avatarLabel->setScaledContents(true);
    m_avatarLabel->setText(account.displayName.left(1).toUpper());

    // Load profile image if available
    if (!account.profileImageUrl.isEmpty()) {
        QNetworkRequest request(account.profileImageUrl);
        QNetworkReply* reply = sharedNetworkManager()->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QPixmap pixmap;
                if (pixmap.loadFromData(reply->readAll())) {
                    // Create circular mask
                    QPixmap rounded(28, 28);
                    rounded.fill(Qt::transparent);
                    QPainter painter(&rounded);
                    painter.setRenderHint(QPainter::Antialiasing);
                    QPainterPath path;
                    path.addEllipse(0, 0, 28, 28);
                    painter.setClipPath(path);
                    painter.drawPixmap(0, 0, pixmap.scaled(28, 28, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                    m_avatarLabel->setPixmap(rounded);
                    m_avatarLabel->setText("");
                }
            }
        });
    }
    layout->addWidget(m_avatarLabel);

    // Name and platform
    QWidget* infoWidget = new QWidget(this);
    infoWidget->setStyleSheet("background: transparent; border: none;");
    QVBoxLayout* infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(1);

    // Name with color underline
    QWidget* nameContainer = new QWidget(infoWidget);
    nameContainer->setStyleSheet("background: transparent;");
    QVBoxLayout* nameContainerLayout = new QVBoxLayout(nameContainer);
    nameContainerLayout->setContentsMargins(0, 0, 0, 0);
    nameContainerLayout->setSpacing(1);

    m_nameLabel = new ElidedLabel(account.displayName, nameContainer);
    m_nameLabel->setStyleSheet("color: #efeff1; font-size: 12px; background: transparent; border: none;");
    nameContainerLayout->addWidget(m_nameLabel);

    // Account color underline under the name
    QWidget* colorUnderline = new QWidget(nameContainer);
    colorUnderline->setFixedHeight(2);
    if (account.color.isValid()) {
        colorUnderline->setStyleSheet(
            QString("background-color: %1;").arg(account.color.name())
        );
    } else {
        colorUnderline->setVisible(false);
    }
    nameContainerLayout->addWidget(colorUnderline);

    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(0);
    nameRow->addWidget(nameContainer);
    nameRow->addStretch();

    infoLayout->addLayout(nameRow);

    auto* platformRow = new QHBoxLayout();
    platformRow->setContentsMargins(0, 0, 0, 0);
    platformRow->setSpacing(0);
    auto* platformLabel = new QLabel(account.platform == PlatformType::Kick ? "Kick" : "Twitch", infoWidget);
    platformLabel->setStyleSheet("color: #71717a; font-size: 10px; background: transparent; border: none;");
    platformRow->addWidget(platformLabel);
    m_loginButton = new QPushButton("Login expired", infoWidget);
    m_loginButton->setObjectName("accountLogin");
    m_loginButton->setCursor(Qt::PointingHandCursor);
    m_loginButton->setToolTip("Log in again");
    m_loginButton->setStyleSheet(
        "QPushButton { color: #f87171; font-size: 10px; font-weight: normal; text-decoration: underline;"
        " background: transparent; border: none; padding: 0 0 0 6px; }"
        "QPushButton:hover { color: #fca5a5; }");
    connect(m_loginButton, &QPushButton::clicked, this, [this] { signInLater(m_accountId, false, window()); });
    platformRow->addWidget(m_loginButton);
    platformRow->addStretch();
    infoLayout->addLayout(platformRow);

    layout->addWidget(infoWidget, 1);

    m_emotesButton = new QPushButton(this);
    m_emotesButton->setObjectName("accountEmotes");
    m_emotesButton->setIconSize(QSize(14, 14));
    connect(m_emotesButton, &QPushButton::clicked, this, &AccountTileWidget::onEmotesClicked);
    layout->addWidget(m_emotesButton);

    // Default checkbox
    m_defaultCheckbox = new DefaultAccountCheckbox(account.isActive, this);
    connect(m_defaultCheckbox, &DefaultAccountCheckbox::clicked, this, [this]() {
        if (!m_isDefault) {
            emit defaultClicked(m_accountId);
        }
    });
    layout->addWidget(m_defaultCheckbox);

    connect(EmoteCache::instance(), &EmoteCache::accountEmotesChanged, this, [this](int id) {
        if (id == m_accountId) updateStatus();
    });
    connect(AccountManager::instance(), &AccountManager::authStateChanged, this, &AccountTileWidget::updateStatus);
    updateStatus();
}

void AccountTileWidget::updateStatus()
{
    const bool isLoginExpired = AccountManager::instance()->isLoginExpired(m_accountId);
    m_loginButton->setVisible(isLoginExpired);

    using State = AccountEmoteStatus::State;
    const auto status = EmoteCache::instance()->accountEmoteStatus(m_accountId);
    QString text = "!";
    QColor color("#fbbf24");
    if (status.state == State::Loaded || status.state == State::Loading) {
        text = status.state == State::Loaded ? QString::number(status.count) : "…";
        color = QColor("#adadb8");
    } else if (isLoginExpired && m_platformType == PlatformType::Twitch) {
        text = "–";  // Come back with the login
        color = QColor("#f87171");
    }

    QPixmap icon = QIcon(":/icons/smile.svg").pixmap(m_emotesButton->iconSize(), devicePixelRatioF());
    QPainter painter(&icon);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(icon.rect(), color);
    painter.end();
    m_emotesButton->setIcon(icon);
    m_emotesButton->setText(text);
    m_emotesButton->setToolTip(accountEmotesText(m_accountId));
    m_emotesButton->setStyleSheet(QString(
        "QPushButton { background: transparent; border: none; color: %1; font-size: 11px; padding: 2px; }").arg(color.name()));
    const bool isClickable = m_platformType == PlatformType::Kick || status.state == State::Rejected || status.state == State::Failed;
    m_emotesButton->setCursor(isClickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void AccountTileWidget::onEmotesClicked()
{
    const auto state = EmoteCache::instance()->accountEmoteStatus(m_accountId).state;
    if (state == AccountEmoteStatus::State::Failed) EmoteCache::instance()->refreshAccountEmotes(m_accountId);
    else if (m_platformType == PlatformType::Kick || state == AccountEmoteStatus::State::Rejected)
        signInLater(m_accountId, true, window());
}

void AccountTileWidget::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    m_defaultCheckbox->setDefault(isDefault);
}

void AccountTileWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        setCursor(Qt::ClosedHandCursor);
    }
    QWidget::mousePressEvent(event);
}

void AccountTileWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        return;
    }

    // Start drag operation
    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData();

    // Store account info in mime data
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << m_accountId << static_cast<int>(m_platformType);
    mimeData->setData("application/x-streamchat-account", data);

    drag->setMimeData(mimeData);
    drag->setPixmap(m_avatarLabel->grab());
    drag->setHotSpot(QPoint(14, 14));  // Center of avatar

    setCursor(Qt::OpenHandCursor);
    drag->exec(Qt::CopyAction);
}

// DefaultAccountCheckbox implementation

DefaultAccountCheckbox::DefaultAccountCheckbox(bool isDefault, QWidget* parent)
    : QWidget(parent)
    , m_isDefault(isDefault)
{
    setFixedSize(22, 22);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
}

void DefaultAccountCheckbox::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    setCursor(isDefault ? Qt::ArrowCursor : Qt::PointingHandCursor);
    update();
}

void DefaultAccountCheckbox::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QRect rect = this->rect();
    int size = qMin(rect.width(), rect.height());
    QRectF circle((rect.width() - size) / 2.0, (rect.height() - size) / 2.0, size, size);

    if (m_isDefault) {
        // Filled purple circle with gradient
        QLinearGradient gradient(circle.topLeft(), circle.bottomRight());
        gradient.setColorAt(0, QColor("#a855f7"));
        gradient.setColorAt(1, QColor("#7c3aed"));
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(circle.adjusted(1, 1, -1, -1));

        // Draw elegant checkmark
        QPen checkPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(checkPen);

        qreal cx = rect.center().x();
        qreal cy = rect.center().y() + 2;

        QPainterPath checkPath;
        checkPath.moveTo(cx - 4, cy);
        checkPath.lineTo(cx - 1, cy + 3);
        checkPath.lineTo(cx + 5, cy - 4);
        painter.drawPath(checkPath);
    } else {
        // Empty circle with border
        QColor borderColor = m_hovered ? QColor("#9147ff") : QColor("#52525b");
        painter.setPen(QPen(borderColor, 1.5));
        painter.setBrush(m_hovered ? QColor(145, 71, 255, 30) : Qt::transparent);
        painter.drawEllipse(circle.adjusted(2, 2, -2, -2));
    }
}

void DefaultAccountCheckbox::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !m_isDefault) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}

void DefaultAccountCheckbox::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void DefaultAccountCheckbox::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}

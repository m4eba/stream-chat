#include "sync_code_widget.h"
#include "services/account_manager.h"
#include "services/sync_manager.h"
#include <QCheckBox>
#include <QDateTime>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QPixmap>
#include <QVBoxLayout>
#include <qrcodegen.hpp>

namespace {
constexpr int CODE_INTERVAL_MS = 400;
constexpr int QR_VERSION = 15;  // Fits the longest code; one size for all keeps the picture still
constexpr int QUIET_ZONE = 4;
constexpr int MODULE_SIZE = 4;
constexpr int CODE_SIZE = (QR_VERSION * 4 + 17 + 2 * QUIET_ZONE) * MODULE_SIZE;

QString countText(qsizetype count, const QString& noun)
{
    return QString("%1 %2%3").arg(count).arg(noun, count == 1 ? "" : "s");
}
}

SyncCodeWidget::SyncCodeWidget(QWidget* parent)
    : QWidget(parent)
    , m_accountsCheck(new QCheckBox(this))
    , m_toggleButton(new QPushButton(this))
    , m_codeLabel(new QLabel(this))
    , m_statusLabel(new QLabel(this))
{
    auto* layout = new QVBoxLayout(this);

    // Fixed line breaks: a tab widget does not make room for wrapped text
    auto* help = new QLabel("On your phone, open StreamChat and go to\n"
                            "Settings > Import from Desktop. Then point the camera at the code.", this);
    layout->addWidget(help);

    m_accountsCheck->setObjectName("syncAccounts");
    layout->addWidget(m_accountsCheck);

    auto* warning = new QLabel("<small>Anyone who sees the code can use your logins. A platform may also<br>"
                               "log out one of the two devices later. Logging in on the phone avoids both.</small>", this);
    warning->setStyleSheet("color: #888888;");
    layout->addWidget(warning);

    m_toggleButton->setObjectName("syncToggle");
    layout->addWidget(m_toggleButton, 0, Qt::AlignLeft);

    m_codeLabel->setObjectName("syncCode");
    m_codeLabel->setFixedSize(CODE_SIZE, CODE_SIZE);
    layout->addWidget(m_codeLabel, 0, Qt::AlignHCenter);

    m_statusLabel->setObjectName("syncStatus");
    m_statusLabel->setAlignment(Qt::AlignHCenter);
    m_statusLabel->setText("\n");  // Reserve the two lines it can have
    m_statusLabel->setMinimumHeight(m_statusLabel->sizeHint().height());
    layout->addWidget(m_statusLabel);
    layout->addStretch();

    m_timer.setInterval(CODE_INTERVAL_MS);
    connect(&m_timer, &QTimer::timeout, this, &SyncCodeWidget::showNextCode);
    connect(m_toggleButton, &QPushButton::clicked, this, [this]() {
        if (m_codes.isEmpty()) showCodes();
        else hideCodes();
    });
    // The codes on screen would not match the choice any more
    connect(m_accountsCheck, &QCheckBox::toggled, this, &SyncCodeWidget::hideCodes);
    hideCodes();
}

void SyncCodeWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    const auto accounts = AccountManager::instance()->getAllAccounts().size();
    m_accountsCheck->setText(QString("Also copy logins (%1)").arg(countText(accounts, "account")));
    m_accountsCheck->setEnabled(accounts > 0);
    if (accounts == 0) m_accountsCheck->setChecked(false);
}

void SyncCodeWidget::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    hideCodes();
}

void SyncCodeWidget::showCodes()
{
    const SyncPayload payload = SyncManager::instance()->createPayload(m_accountsCheck->isChecked());
    if (payload.channels.isEmpty() && payload.accounts.isEmpty()) {
        m_statusLabel->setText("There is nothing to copy yet.");
        return;
    }
    m_codes = splitIntoSyncCodes(payload.toData());
    if (m_codes.isEmpty()) {
        m_statusLabel->setText("There is too much to copy with a code.");
        return;
    }
    m_expiresAt = payload.expiresAt;
    m_current = -1;
    m_toggleButton->setText("Hide Code");
    showNextCode();
    m_timer.start();
}

void SyncCodeWidget::hideCodes()
{
    m_timer.stop();
    m_codes.clear();
    m_codeLabel->clear();
    m_statusLabel->clear();
    m_toggleButton->setText("Show Code");
}

void SyncCodeWidget::showNextCode()
{
    const qint64 left = QDateTime::currentDateTime().secsTo(m_expiresAt);
    if (left <= 0) {
        hideCodes();
        m_statusLabel->setText("The code has expired.");
        return;
    }

    const int previous = m_current;
    m_current = (m_current + 1) % int(m_codes.size());
    if (m_current != previous) {
        const qreal ratio = devicePixelRatioF();
        const int pixels = qRound(CODE_SIZE * ratio);
        QPixmap pixmap = QPixmap::fromImage(renderCode(m_codes.at(m_current)).scaled(pixels, pixels));
        pixmap.setDevicePixelRatio(ratio);
        m_codeLabel->setPixmap(pixmap);
    }

    const QString time = QString("%1:%2").arg(left / 60).arg(left % 60, 2, 10, QChar('0'));
    m_statusLabel->setText(m_codes.size() == 1 ? QString("Valid for %1").arg(time)
        : QString("%1 codes take turns. Hold the phone still until it has them all.\nValid for %2")
              .arg(m_codes.size()).arg(time));
}

// One pixel per module
QImage SyncCodeWidget::renderCode(const QString& code)
{
    using namespace qrcodegen;
    const QrCode qr = QrCode::encodeSegments(QrSegment::makeSegments(code.toLatin1().constData()),
                                             QrCode::Ecc::LOW, QR_VERSION, QR_VERSION);
    const int size = qr.getSize() + 2 * QUIET_ZONE;
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(Qt::white);
    for (int y = 0; y < qr.getSize(); ++y) {
        for (int x = 0; x < qr.getSize(); ++x) {
            if (qr.getModule(x, y)) image.setPixelColor(x + QUIET_ZONE, y + QUIET_ZONE, Qt::black);
        }
    }
    return image;
}

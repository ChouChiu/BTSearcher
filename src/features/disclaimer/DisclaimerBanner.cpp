// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerBanner.h"

#include "features/disclaimer/DisclaimerDialog.h"
#include "features/disclaimer/DisclaimerService.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QStyle>

namespace btsearcher {
namespace {

QColor blendColors(const QColor& base, const QColor& tint, qreal ratio) {
    const qreal inv = 1.0 - ratio;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * ratio),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * ratio),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * ratio));
}

} // namespace

DisclaimerBanner::DisclaimerBanner(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("disclaimerBanner"));
    setFrameShape(QFrame::StyledPanel);
    setFrameShadow(QFrame::Plain);
    setAutoFillBackground(true);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(8);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_iconLabel);

    m_textLabel = new QLabel(this);
    m_textLabel->setWordWrap(true);
    m_textLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(m_textLabel, 1);

    m_detailsButton = new QPushButton(this);
    m_detailsButton->setAutoDefault(false);
    m_detailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_detailsButton);

    connect(m_detailsButton, &QPushButton::clicked, this, [this]() {
        emit detailsRequested();
        DisclaimerDialog::showDetails(window());
    });

    updateIcons();
    updateNativePalette();
    retranslateUi();
}

void DisclaimerBanner::retranslateUi() {
    m_textLabel->setText(DisclaimerService::shortBannerText());
    m_detailsButton->setText(tr("Details"));
    m_detailsButton->setToolTip(tr("View the full legal disclaimer and terms of use"));
}

void DisclaimerBanner::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
            if (!m_updatingPalette) {
                updateNativePalette();
            }
            break;
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateIcons();
            if (!m_updatingPalette) {
                updateNativePalette();
            }
            break;
        default:
            break;
        }
    }
    QFrame::changeEvent(event);
}

void DisclaimerBanner::updateNativePalette() {
    m_updatingPalette = true;

    QPalette pal = QApplication::palette();
    const QColor windowColor = pal.color(QPalette::Window);
    const bool isDark = windowColor.lightness() < 128;

    // Subtle palette-aware warning tint derived from the active system palette.
    const QColor warningAccent = QColor::fromHsl(38, isDark ? 190 : 215, isDark ? 115 : 135);
    const QColor tintedBg = blendColors(windowColor, warningAccent, isDark ? 0.16 : 0.12);
    const QColor tintedBorder = blendColors(pal.color(QPalette::Mid), warningAccent, isDark ? 0.35 : 0.45);

    pal.setColor(QPalette::Window, tintedBg);
    pal.setColor(QPalette::Mid, tintedBorder);
    setPalette(pal);

    m_updatingPalette = false;
}

void DisclaimerBanner::updateIcons() {
    const QIcon warningIcon =
        QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning));
    m_iconLabel->setPixmap(warningIcon.pixmap(16, 16));
}

} // namespace btsearcher

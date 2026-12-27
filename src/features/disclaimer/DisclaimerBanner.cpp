// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerBanner.h"

#include "features/disclaimer/DisclaimerDialog.h"
#include "features/disclaimer/DisclaimerService.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPushButton>

#include <ElaIcon.h>
#include <ElaTheme.h>

#include <algorithm>

namespace btsearcher {
namespace {

QFont compactFooterFont(const QFont& base) {
    QFont f = base;
    if (f.pointSizeF() > 0.0) {
        f.setPointSizeF(std::max(8.5, f.pointSizeF() - 1.0));
    }
    return f;
}

} // namespace

DisclaimerBanner::DisclaimerBanner(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("disclaimerBanner"));
    setFrameShape(QFrame::NoFrame);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 4, 8, 4);
    layout->setSpacing(6);

    const QFont subtleFont = compactFooterFont(font());

    m_iconLabel = new QLabel(this);
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);

    m_textLabel = new QLabel(this);
    m_textLabel->setFont(subtleFont);
    m_textLabel->setWordWrap(true);
    m_textLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(m_textLabel, 1, Qt::AlignVCenter);

    m_detailsButton = new QPushButton(this);
    m_detailsButton->setFont(subtleFont);
    m_detailsButton->setFlat(true);
    m_detailsButton->setAutoDefault(false);
    m_detailsButton->setCursor(Qt::PointingHandCursor);
    m_detailsButton->setFocusPolicy(Qt::StrongFocus);
    m_detailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_detailsButton, 0, Qt::AlignVCenter);

    connect(m_detailsButton, &QPushButton::clicked, this, [this]() {
        emit detailsRequested();
        DisclaimerDialog::showDetails(window());
    });
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        updateNativePalette();
        updateIcons();
        update();
    });

    updateIcons();
    updateNativePalette();
    retranslateUi();
}

void DisclaimerBanner::retranslateUi() {
    m_textLabel->setText(DisclaimerService::shortBannerText());
    m_detailsButton->setText(tr("Details"));
    m_detailsButton->setAccessibleName(tr("Legal disclaimer details"));
    m_detailsButton->setToolTip(tr("Open legal disclaimer"));
}

void DisclaimerBanner::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::FontChange: {
            const QFont subtleFont = compactFooterFont(font());
            if (m_textLabel != nullptr) {
                m_textLabel->setFont(subtleFont);
            }
            if (m_detailsButton != nullptr) {
                m_detailsButton->setFont(subtleFont);
            }
            break;
        }
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::ThemeChange:
            if (!m_updatingPalette) {
                updateNativePalette();
                updateIcons();
                update();
            }
            break;
        default:
            break;
        }
    }
    QFrame::changeEvent(event);
}

void DisclaimerBanner::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);

    QPainter painter(this);
    const QColor hairline = ElaThemeColor(eTheme->getThemeMode(), BasicBaseLine);
    painter.setPen(hairline);
    painter.drawLine(0, 0, width() - 1, 0);
}

void DisclaimerBanner::updateNativePalette() {
    m_updatingPalette = true;
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    if (m_textLabel != nullptr) {
        QPalette pal = m_textLabel->palette();
        pal.setColor(QPalette::WindowText, ElaThemeColor(mode, BasicTextNoFocus));
        m_textLabel->setPalette(pal);
    }
    if (m_detailsButton != nullptr) {
        const QColor accent = ElaThemeColor(mode, PrimaryNormal);
        const bool dark = (mode == ElaThemeType::Dark);
        const QColor hoverBg = dark ? QColor(accent.red(), accent.green(), accent.blue(), 42)
                                    : QColor(accent.red(), accent.green(), accent.blue(), 26);
        const QColor pressedBg = dark ? QColor(accent.red(), accent.green(), accent.blue(), 68)
                                      : QColor(accent.red(), accent.green(), accent.blue(), 46);
        m_detailsButton->setStyleSheet(
            QStringLiteral("QPushButton { color: %1; background: transparent; border: 1px solid transparent; "
                           "border-radius: 5px; padding: 2px 8px; font-weight: 600; } "
                           "QPushButton:hover { background-color: rgba(%2, %3, %4, %5); } "
                           "QPushButton:pressed { background-color: rgba(%6, %7, %8, %9); } "
                           "QPushButton:focus { border: 1px solid %1; background-color: rgba(%2, %3, %4, %5); "
                           "outline: none; }")
                .arg(accent.name())
                .arg(hoverBg.red())
                .arg(hoverBg.green())
                .arg(hoverBg.blue())
                .arg(hoverBg.alpha())
                .arg(pressedBg.red())
                .arg(pressedBg.green())
                .arg(pressedBg.blue())
                .arg(pressedBg.alpha()));
    }
    m_updatingPalette = false;
}

void DisclaimerBanner::updateIcons() {
    if (m_iconLabel == nullptr) {
        return;
    }
    const QColor muted = ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus);
    m_iconLabel->setPixmap(ElaIcon::getInstance()->getElaIcon(ElaIconType::CircleInfo, 14, muted).pixmap(14, 14));
}

} // namespace btsearcher

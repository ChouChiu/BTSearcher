// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerBanner.h"

#include "features/disclaimer/DisclaimerDialog.h"
#include "features/disclaimer/DisclaimerService.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QStyle>

#include <algorithm>
#include <cstdlib>

namespace btsearcher {
namespace {

QFont compactFooterFont(const QFont& base) {
    QFont f = base;
    if (f.pointSizeF() > 0.0) {
        f.setPointSizeF(std::max(8.0, f.pointSizeF() - 1.0));
    }
    return f;
}

} // namespace

DisclaimerBanner::DisclaimerBanner(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("disclaimerBanner"));
    setFrameShape(QFrame::NoFrame);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 3, 4, 2);
    layout->setSpacing(6);

    const QFont subtleFont = compactFooterFont(font());

    m_iconLabel = new QLabel(this);
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);

    m_textLabel = new QLabel(this);
    m_textLabel->setFont(subtleFont);
    m_textLabel->setWordWrap(true);
    m_textLabel->setForegroundRole(QPalette::PlaceholderText);
    m_textLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(m_textLabel, 1, Qt::AlignVCenter);

    m_detailsButton = new QPushButton(this);
    m_detailsButton->setFont(subtleFont);
    m_detailsButton->setFlat(true);
    m_detailsButton->setAutoDefault(false);
    m_detailsButton->setCursor(Qt::PointingHandCursor);
    m_detailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_detailsButton, 0, Qt::AlignVCenter);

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
            if (!m_updatingPalette) {
                updateNativePalette();
                updateIcons();
                update();
            }
            break;
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateIcons();
            if (!m_updatingPalette) {
                updateNativePalette();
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
    QColor hairline = QApplication::palette().color(QPalette::Mid);
    hairline.setAlpha(QApplication::palette().color(QPalette::Window).lightness() < 128 ? 110 : 120);
    painter.setPen(hairline);
    painter.drawLine(0, 0, width() - 1, 0);
}

void DisclaimerBanner::updateNativePalette() {
    m_updatingPalette = true;

    const QPalette appPal = QApplication::palette();
    if (m_textLabel != nullptr) {
        m_textLabel->setForegroundRole(QPalette::PlaceholderText);
        m_textLabel->setPalette(appPal);
    }
    if (m_detailsButton != nullptr) {
        QPalette linkPal = appPal;
        const QColor windowColor = appPal.color(QPalette::Window);
        QColor linkColor = appPal.color(QPalette::Link);
        if (!linkColor.isValid() || std::abs(linkColor.lightness() - windowColor.lightness()) < 70) {
            linkColor = windowColor.lightness() < 128 ? QColor(88, 190, 242) : QColor(26, 111, 212);
        }
        linkPal.setColor(QPalette::Active, QPalette::ButtonText, linkColor);
        linkPal.setColor(QPalette::Inactive, QPalette::ButtonText, linkColor);
        linkPal.setColor(QPalette::Active, QPalette::WindowText, linkColor);
        linkPal.setColor(QPalette::Inactive, QPalette::WindowText, linkColor);
        m_detailsButton->setPalette(linkPal);
    }

    m_updatingPalette = false;
}

void DisclaimerBanner::updateIcons() {
    const QIcon infoIcon =
        QIcon::fromTheme(QStringLiteral("dialog-information"), style()->standardIcon(QStyle::SP_MessageBoxInformation));
    m_iconLabel->setPixmap(infoIcon.pixmap(14, 14));
}

} // namespace btsearcher

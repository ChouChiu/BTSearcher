// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerBanner.h"

#include "features/disclaimer/DisclaimerDialog.h"
#include "features/disclaimer/DisclaimerService.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>

namespace btsearcher {

DisclaimerBanner::DisclaimerBanner(QWidget* parent)
    : QFrame(parent) {
    setObjectName(QStringLiteral("disclaimerBanner"));
    setFrameShape(QFrame::StyledPanel);
    setFrameShadow(QFrame::Plain);
    setStyleSheet(QStringLiteral(
        "QFrame#disclaimerBanner {"
        "  background-color: rgba(245, 158, 11, 0.14);"
        "  border: 1px solid rgba(245, 158, 11, 0.45);"
        "  border-radius: 6px;"
        "}"
    ));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(8);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(16, 16));
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_iconLabel);

    m_textLabel = new QLabel(this);
    m_textLabel->setWordWrap(true);
    m_textLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(m_textLabel, 1);

    m_detailsButton = new QPushButton(this);
    m_detailsButton->setFlat(true);
    m_detailsButton->setCursor(Qt::PointingHandCursor);
    m_detailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_detailsButton);

    connect(m_detailsButton, &QPushButton::clicked, this, [this]() {
        emit detailsRequested();
        DisclaimerDialog::showDetails(window());
    });

    retranslateUi();
}

void DisclaimerBanner::retranslateUi() {
    m_textLabel->setText(DisclaimerService::shortBannerText());
    m_detailsButton->setText(tr("Details"));
    m_detailsButton->setToolTip(tr("View the full legal disclaimer and terms of use"));
}

void DisclaimerBanner::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QFrame::changeEvent(event);
}

} // namespace btsearcher

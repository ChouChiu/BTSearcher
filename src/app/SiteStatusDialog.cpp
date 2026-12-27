// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/SiteStatusDialog.h"

#include "app/AccessibilityHelper.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractItemView>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QVBoxLayout>

#include <ElaPushButton.h>
#include <ElaTableView.h>
#include <ElaTheme.h>

#include <algorithm>

namespace btsearcher {

SiteStatusDialog::SiteStatusDialog(const QList<SiteStatusRow>& rows, bool showSettingsAction, QWidget* parent)
    : ElaDialog(parent) {
    setWindowTitle(tr("Site Search Status"));
    setAccessibleName(tr("Site Search Status"));
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    resize(740, 460);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 12, 18, 16);
    layout->setSpacing(12);

    auto* model = new QStandardItemModel(0, 3, this);
    model->setHorizontalHeaderLabels({tr("Site"), tr("Status"), tr("Details")});

    QList<SiteStatusRow> sorted = rows;
    std::ranges::stable_sort(sorted,
                             [](const SiteStatusRow& a, const SiteStatusRow& b) { return a.isError && !b.isError; });

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    const QColor errorColor = statusDangerColor(dark);
    const QColor okColor = statusSuccessColor(dark);

    auto* table = new ElaTableView(this);
    table->setAccessibleName(tr("Per-site search status table"));
    table->setModel(model);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setWordWrap(true);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->verticalHeader()->setMinimumSectionSize(32);

    QFont statusFont = table->font();
    statusFont.setWeight(QFont::DemiBold);

    for (const SiteStatusRow& row : sorted) {
        auto* siteItem = new QStandardItem(row.siteName);
        auto* stateItem = new QStandardItem(row.isError ? tr("Error") : tr("OK"));
        stateItem->setFont(statusFont);
        stateItem->setForeground(row.isError ? errorColor : okColor);
        auto* detailItem = new QStandardItem(row.status);
        detailItem->setToolTip(row.status);
        model->appendRow({siteItem, stateItem, detailItem});
    }

    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(table, 1);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);
    footer->addStretch(1);
    ElaPushButton* settingsBtn = nullptr;
    if (showSettingsAction) {
        settingsBtn = new ElaPushButton(tr("Open Settings..."), this);
        settingsBtn->setAccessibleName(tr("Open site settings"));
        connect(settingsBtn, &QPushButton::clicked, this, [this]() {
            accept();
            emit openSettingsRequested();
        });
        footer->addWidget(settingsBtn);
    }
    auto* closeBtn = new ElaPushButton(tr("Close"), this);
    closeBtn->setAccessibleName(tr("Close"));
    closeBtn->setIsAccent(true);
    closeBtn->setDefault(true);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(closeBtn);
    layout->addLayout(footer);

    if (settingsBtn != nullptr) {
        QWidget::setTabOrder(table, settingsBtn);
        QWidget::setTabOrder(settingsBtn, closeBtn);
    } else {
        QWidget::setTabOrder(table, closeBtn);
    }
    AccessibilityHelper::configureAppBarButtons(this);
}

} // namespace btsearcher

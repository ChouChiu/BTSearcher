// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/SiteStatusDialog.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QColor>
#include <QDialogButtonBox>
#include <QFont>
#include <QHeaderView>
#include <QPalette>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>

namespace btsearcher {

SiteStatusDialog::SiteStatusDialog(const QList<SiteStatusRow>& rows, bool showSettingsAction, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Site Search Status"));
    setAccessibleName(tr("Site Search Status"));
    setModal(true);
    resize(740, 440);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* table = new QTableWidget(0, 3, this);
    table->setAccessibleName(tr("Per-site search status table"));
    table->setHorizontalHeaderLabels({tr("Site"), tr("Status"), tr("Details")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setWordWrap(true);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setMinimumSectionSize(fontMetrics().height() + 10);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);

    QList<SiteStatusRow> sorted = rows;
    std::ranges::stable_sort(sorted,
                             [](const SiteStatusRow& a, const SiteStatusRow& b) { return a.isError && !b.isError; });

    const bool darkPalette = QApplication::palette().color(QPalette::Window).lightness() < 128;
    const QColor errorColor = darkPalette ? QColor(248, 113, 113) : QColor(185, 28, 28);
    const QColor okColor = darkPalette ? QColor(74, 222, 128) : QColor(21, 128, 61);

    QFont statusFont = table->font();
    statusFont.setWeight(QFont::DemiBold);

    table->setRowCount(static_cast<int>(sorted.size()));
    for (int i = 0; i < sorted.size(); ++i) {
        const SiteStatusRow& row = sorted.at(i);
        auto* siteItem = new QTableWidgetItem(row.siteName);
        auto* stateItem = new QTableWidgetItem(row.isError ? tr("Error") : tr("OK"));
        stateItem->setFont(statusFont);
        stateItem->setForeground(row.isError ? errorColor : okColor);
        auto* detailItem = new QTableWidgetItem(row.status);
        detailItem->setToolTip(row.status);

        table->setItem(i, 0, siteItem);
        table->setItem(i, 1, stateItem);
        table->setItem(i, 2, detailItem);
    }
    layout->addWidget(table, 1);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::accept);
    if (showSettingsAction) {
        QPushButton* settingsBtn = buttonBox->addButton(tr("Open Settings..."), QDialogButtonBox::ActionRole);
        connect(settingsBtn, &QPushButton::clicked, this, [this]() {
            accept();
            emit openSettingsRequested();
        });
    }
    layout->addWidget(buttonBox);
}

} // namespace btsearcher

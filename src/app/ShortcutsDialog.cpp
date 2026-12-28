// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ShortcutsDialog.h"

#include "app/AccessibilityHelper.h"

#include <QAbstractItemView>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QVBoxLayout>

#include <ElaPushButton.h>
#include <ElaTableView.h>

#include <array>

namespace btsearcher {

ShortcutsDialog::ShortcutsDialog(QWidget* parent) : ElaDialog(parent) {
    setWindowTitle(tr("Keyboard Shortcuts"));
    setAccessibleName(tr("Keyboard Shortcuts"));
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    resize(580, 480);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 12, 18, 16);
    layout->setSpacing(12);

    auto* model = new QStandardItemModel(0, 2, this);
    model->setHorizontalHeaderLabels({tr("Shortcut"), tr("Action")});

    struct Entry {
        QString key;
        QString desc;
    };

    const std::array<Entry, 18> entries = {{
        {QStringLiteral("Ctrl+F / Ctrl+L"), tr("Focus search or page filter input")},
        {QStringLiteral("Ctrl+Shift+F"), tr("Focus results filter input")},
        {QStringLiteral("F5"), tr("Re-run current search")},
        {QStringLiteral("F6 / Shift+F6"), tr("Cycle focus across workspace panes")},
        {QStringLiteral("Esc"), tr("Cancel active search or close overlay")},
        {QStringLiteral("Ctrl+1 / Ctrl+2 / Ctrl+3"), tr("Switch between Search, Favorites, and History")},
        {QStringLiteral("Ctrl+G"), tr("Toggle list view and release-group view")},
        {QStringLiteral("Ctrl+Shift+D"), tr("Show or hide detail panel")},
        {QStringLiteral("Ctrl+C"), tr("Copy magnet links for selected rows")},
        {QStringLiteral("Ctrl+O / Enter"), tr("Open selected item in BitTorrent client or run primary action")},
        {QStringLiteral("Ctrl+D"), tr("Toggle favorite for selected item")},
        {QStringLiteral("Shift+F10"), tr("Open context menu for focused row")},
        {QStringLiteral("Delete"), tr("Remove selected item in Favorites or History")},
        {QStringLiteral("Ctrl+,"), tr("Open Settings")},
        {QStringLiteral("F1"), tr("Open Keyboard Shortcuts")},
        {QStringLiteral("Shift+F1"), tr("Open About dialog")},
        {QStringLiteral("Tab / Shift+Tab"), tr("Move focus across controls")},
        {QStringLiteral("Ctrl+Q"), tr("Quit application")},
    }};

    auto* table = new ElaTableView(this);
    table->setAccessibleName(tr("Keyboard shortcuts reference"));
    table->setModel(model);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(32);

    QFont keyFont = table->font();
    keyFont.setStyleHint(QFont::Monospace);
    keyFont.setWeight(QFont::DemiBold);

    for (const auto& e : entries) {
        auto* keyItem = new QStandardItem(e.key);
        keyItem->setFont(keyFont);
        auto* descItem = new QStandardItem(e.desc);
        model->appendRow({keyItem, descItem});
    }

    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    table->setColumnWidth(0, 215);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->setFocus();
    layout->addWidget(table, 1);

    auto* footer = new QHBoxLayout();
    footer->addStretch(1);
    auto* closeBtn = new ElaPushButton(tr("Close"), this);
    closeBtn->setIsAccent(true);
    closeBtn->setDefault(true);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(closeBtn);
    layout->addLayout(footer);

    QWidget::setTabOrder(table, closeBtn);
    AccessibilityHelper::configureAppBarButtons(this);
}

} // namespace btsearcher

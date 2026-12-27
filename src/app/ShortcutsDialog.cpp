// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ShortcutsDialog.h"

#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QFont>
#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <array>

namespace btsearcher {

ShortcutsDialog::ShortcutsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Keyboard Shortcuts"));
    setAccessibleName(tr("Keyboard Shortcuts"));
    setModal(true);
    resize(560, 440);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* table = new QTableWidget(0, 2, this);
    table->setAccessibleName(tr("Keyboard shortcuts reference"));
    table->setHorizontalHeaderLabels({tr("Shortcut"), tr("Action")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 10);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);

    struct Entry {
        QString key;
        QString desc;
    };

    const std::array<Entry, 15> entries = {{
        {QStringLiteral("Ctrl+F / Ctrl+L"), tr("Focus search input")},
        {QStringLiteral("Ctrl+Shift+F"), tr("Focus quick filter input")},
        {QStringLiteral("F5"), tr("Re-run current search")},
        {QStringLiteral("Esc"), tr("Cancel active search or dismiss banner")},
        {QStringLiteral("Ctrl+1 / Ctrl+2 / Ctrl+3"), tr("Switch between Results, Favorites, and History tabs")},
        {QStringLiteral("Ctrl+G"), tr("Toggle list view and grouped view")},
        {QStringLiteral("Ctrl+Shift+D"), tr("Show or hide detail panel")},
        {QStringLiteral("Ctrl+C"), tr("Copy magnet link(s) for selected row(s)")},
        {QStringLiteral("Ctrl+O / Enter"), tr("Open selected item in BitTorrent client or copy magnet")},
        {QStringLiteral("Ctrl+D"), tr("Add or remove favorite for selected item")},
        {QStringLiteral("Delete"), tr("Remove selected item in Favorites or History")},
        {QStringLiteral("Ctrl+,"), tr("Open Settings")},
        {QStringLiteral("F1"), tr("Show this Keyboard Shortcuts dialog")},
        {QStringLiteral("Tab / Shift+Tab"), tr("Move keyboard focus across controls")},
        {QStringLiteral("Ctrl+Q"), tr("Quit application")},
    }};

    QFont keyFont = table->font();
    keyFont.setStyleHint(QFont::Monospace);
    keyFont.setWeight(QFont::DemiBold);

    table->setRowCount(static_cast<int>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const int row = static_cast<int>(i);
        auto* keyItem = new QTableWidgetItem(entries[i].key);
        keyItem->setFont(keyFont);
        auto* descItem = new QTableWidgetItem(entries[i].desc);
        table->setItem(row, 0, keyItem);
        table->setItem(row, 1, descItem);
    }
    table->resizeRowsToContents();
    layout->addWidget(table, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);
}

} // namespace btsearcher

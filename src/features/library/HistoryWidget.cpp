// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/HistoryWidget.h"

#include <QAbstractItemView>
#include <QAction>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

namespace btsearcher {
namespace {

enum HistoryColumn { ColQuery = 0, ColCategory, ColMetadataId, ColResults, ColTime, ColCount };

constexpr int kEntryIdRole = Qt::UserRole;
constexpr int kSortKeyRole = Qt::UserRole + 1;

class Int64SortItem : public QTableWidgetItem {
public:
    Int64SortItem(const QString& text, qint64 sortKey) : QTableWidgetItem(text) { setData(kSortKeyRole, sortKey); }

    bool operator<(const QTableWidgetItem& other) const override {
        const QVariant lhs = data(kSortKeyRole);
        const QVariant rhs = other.data(kSortKeyRole);
        if (lhs.isValid() && rhs.isValid()) {
            return lhs.toLongLong() < rhs.toLongLong();
        }
        return QTableWidgetItem::operator<(other);
    }
};

} // namespace

HistoryWidget::HistoryWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);

    auto* toolbarLayout = new QHBoxLayout();
    m_searchAgainButton = new QPushButton(this);
    m_removeButton = new QPushButton(this);
    m_clearAllButton = new QPushButton(this);
    m_countLabel = new QLabel(this);

    toolbarLayout->addWidget(m_searchAgainButton);
    toolbarLayout->addWidget(m_removeButton);
    toolbarLayout->addWidget(m_clearAllButton);
    toolbarLayout->addStretch(1);
    toolbarLayout->addWidget(m_countLabel);
    rootLayout->addLayout(toolbarLayout);

    m_table = new QTableWidget(0, ColCount, this);
    m_table->setAccessibleName(tr("Search history list"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setSortingEnabled(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(qMax(24, fontMetrics().height() + 8));
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->setColumnWidth(ColQuery, 280);
    m_table->setColumnWidth(ColCategory, 120);
    m_table->setColumnWidth(ColMetadataId, 130);
    m_table->setColumnWidth(ColResults, 80);
    m_table->setColumnWidth(ColTime, 150);
    rootLayout->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &HistoryWidget::updateActionStates);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*column*/) {
        if (row >= 0) {
            m_table->selectRow(row);
            triggerSearchForSelected();
        }
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &HistoryWidget::showContextMenu);

    connect(m_searchAgainButton, &QPushButton::clicked, this, &HistoryWidget::triggerSearchForSelected);
    connect(m_removeButton, &QPushButton::clicked, this, &HistoryWidget::removeSelectedEntry);
    connect(m_clearAllButton, &QPushButton::clicked, this, &HistoryWidget::clearAllHistory);

    auto* returnShortcut = new QShortcut(QKeySequence(Qt::Key_Return), m_table);
    returnShortcut->setContext(Qt::WidgetShortcut);
    connect(returnShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* enterShortcut = new QShortcut(QKeySequence(Qt::Key_Enter), m_table);
    enterShortcut->setContext(Qt::WidgetShortcut);
    connect(enterShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &HistoryWidget::removeSelectedEntry);

    updateIcons();
    retranslateUi();
    refresh();
}

void HistoryWidget::refresh() {
    m_entries = m_repo.listHistory();
    m_entriesById.clear();
    m_entriesById.reserve(m_entries.size());
    for (const SearchHistoryEntry& entry : m_entries) {
        m_entriesById.insert(entry.id, entry);
    }

    const bool sortingWasEnabled = m_table->isSortingEnabled();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_entries.size()));

    for (int row = 0; row < m_entries.size(); ++row) {
        const SearchHistoryEntry& entry = m_entries.at(row);

        auto* queryItem = new QTableWidgetItem(entry.rawQuery);
        queryItem->setData(kEntryIdRole, entry.id);
        queryItem->setToolTip(entry.rawQuery);

        auto* categoryItem = new QTableWidgetItem(categoryDisplayName(entry.category));
        auto* metadataItem = new QTableWidgetItem(entry.metadataId);

        auto* resultsItem = new Int64SortItem(QString::number(entry.resultCount), entry.resultCount);
        resultsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString timeText = entry.searchedAt.isValid()
                                     ? entry.searchedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                     : QStringLiteral("-");
        const qint64 timeKey = entry.searchedAt.isValid() ? entry.searchedAt.toMSecsSinceEpoch() : 0;
        auto* timeItem = new Int64SortItem(timeText, timeKey);

        m_table->setItem(row, ColQuery, queryItem);
        m_table->setItem(row, ColCategory, categoryItem);
        m_table->setItem(row, ColMetadataId, metadataItem);
        m_table->setItem(row, ColResults, resultsItem);
        m_table->setItem(row, ColTime, timeItem);
    }

    m_table->setSortingEnabled(sortingWasEnabled);
    updateCountLabel();
    updateActionStates();
}

void HistoryWidget::retranslateUi() {
    m_searchAgainButton->setText(tr("Search Again"));
    m_removeButton->setText(tr("Remove"));
    m_clearAllButton->setText(tr("Clear All"));

    m_table->setHorizontalHeaderLabels({tr("Query"), tr("Category"), tr("Metadata ID"), tr("Results"), tr("Time")});

    // Update localized category display names in existing rows.
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
        QTableWidgetItem* categoryItem = m_table->item(row, ColCategory);
        if (queryItem == nullptr || categoryItem == nullptr) {
            continue;
        }
        const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
        const auto it = m_entriesById.constFind(id);
        if (it != m_entriesById.constEnd()) {
            categoryItem->setText(categoryDisplayName(it.value().category));
        }
    }

    updateCountLabel();
}

void HistoryWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        if (event->type() == QEvent::LanguageChange) {
            retranslateUi();
        } else if (event->type() == QEvent::StyleChange || event->type() == QEvent::ThemeChange) {
            updateIcons();
        } else if (event->type() == QEvent::FontChange) {
            m_table->verticalHeader()->setDefaultSectionSize(qMax(24, fontMetrics().height() + 8));
        }
    }
    QWidget::changeEvent(event);
}

std::optional<SearchHistoryEntry> HistoryWidget::selectedEntry() const {
    const int row = m_table->currentRow();
    if (row < 0) {
        return std::nullopt;
    }
    const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
    if (queryItem == nullptr) {
        return std::nullopt;
    }
    const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
    const auto it = m_entriesById.constFind(id);
    if (it == m_entriesById.constEnd()) {
        return std::nullopt;
    }
    return it.value();
}

void HistoryWidget::updateActionStates() {
    const bool hasSelection = selectedEntry().has_value();
    m_searchAgainButton->setEnabled(hasSelection);
    m_removeButton->setEnabled(hasSelection);
    m_clearAllButton->setEnabled(m_table->rowCount() > 0);
}

void HistoryWidget::updateCountLabel() {
    m_countLabel->setText(tr("%n history item(s)", "", m_table->rowCount()));
}

void HistoryWidget::updateIcons() {
    m_searchAgainButton->setIcon(
        QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))));
    m_removeButton->setIcon(
        QIcon::fromTheme(QStringLiteral("edit-delete"), style()->standardIcon(QStyle::SP_TrashIcon)));
    m_clearAllButton->setIcon(QIcon::fromTheme(
        QStringLiteral("edit-clear-history"),
        QIcon::fromTheme(QStringLiteral("edit-clear"), style()->standardIcon(QStyle::SP_DialogDiscardButton))));
}

void HistoryWidget::triggerSearchForSelected() {
    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }
    emit searchRequested(entry->rawQuery, entry->category);
}

void HistoryWidget::removeSelectedEntry() {
    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }

    if (auto res = m_repo.removeHistory(entry->id); !res.has_value()) {
        QMessageBox::warning(this, tr("Search History"), tr("Failed to remove history entry: %1").arg(res.error()));
        return;
    }

    refresh();
}

void HistoryWidget::clearAllHistory() {
    if (m_table->rowCount() == 0) {
        return;
    }

    const auto reply = QMessageBox::question(this, tr("Clear Search History"),
                                             tr("Are you sure you want to clear all search history?"),
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    if (auto res = m_repo.clearHistory(); !res.has_value()) {
        QMessageBox::warning(this, tr("Search History"), tr("Failed to clear search history: %1").arg(res.error()));
        return;
    }

    refresh();
}

void HistoryWidget::showContextMenu(const QPoint& pos) {
    const QTableWidgetItem* clickedItem = m_table->itemAt(pos);
    if (clickedItem != nullptr) {
        m_table->selectRow(clickedItem->row());
    }

    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }

    QMenu menu(this);
    QAction* searchAgainAction = menu.addAction(m_searchAgainButton->icon(), tr("Search Again"));
    connect(searchAgainAction, &QAction::triggered, this, &HistoryWidget::triggerSearchForSelected);

    QAction* removeAction = menu.addAction(m_removeButton->icon(), tr("Remove"));
    connect(removeAction, &QAction::triggered, this, &HistoryWidget::removeSelectedEntry);

    menu.addSeparator();

    QAction* clearAllAction = menu.addAction(m_clearAllButton->icon(), tr("Clear All"));
    clearAllAction->setEnabled(m_table->rowCount() > 0);
    connect(clearAllAction, &QAction::triggered, this, &HistoryWidget::clearAllHistory);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

} // namespace btsearcher

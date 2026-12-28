// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/HistoryWidget.h"

#include "shared/ui/FluentDialogs.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QShortcut>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaMenu.h>
#include <ElaPushButton.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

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

void applyMutedPalette(QLabel* label) {
    if (label == nullptr) {
        return;
    }
    QPalette pal = QApplication::palette();
    const QColor muted = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
    pal.setColor(QPalette::Active, QPalette::WindowText, muted);
    pal.setColor(QPalette::Inactive, QPalette::WindowText, muted);
    label->setPalette(pal);
}

bool matchesHistoryFilter(const SearchHistoryEntry& entry, const QString& needle) {
    if (needle.isEmpty()) {
        return true;
    }
    return entry.rawQuery.contains(needle, Qt::CaseInsensitive) ||
           entry.metadataId.contains(needle, Qt::CaseInsensitive) ||
           categoryDisplayName(entry.category).contains(needle, Qt::CaseInsensitive);
}

} // namespace

HistoryWidget::HistoryWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 12);
    rootLayout->setSpacing(10);

    auto* toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(6);

    auto* filterEdit = new ElaLineEdit(this);
    filterEdit->setIsClearButtonEnable(false);
    filterEdit->setMinimumWidth(220);
    filterEdit->setMaximumWidth(340);
    attachLineEditLeadingIcon(filterEdit, ElaIconType::MagnifyingGlass, 13);
    attachLineEditClearAction(filterEdit, 12);
    m_filterEdit = filterEdit;
    toolbarLayout->addWidget(m_filterEdit);

    toolbarLayout->addSpacing(4);

    auto* searchAgainBtn = new ElaToolButton(this);
    searchAgainBtn->setIsTransparent(true);
    searchAgainBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_searchAgainButton = searchAgainBtn;

    auto* removeBtn = new ElaToolButton(this);
    removeBtn->setIsTransparent(true);
    removeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_removeButton = removeBtn;

    auto* clearAllBtn = new ElaToolButton(this);
    clearAllBtn->setIsTransparent(true);
    clearAllBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_clearAllButton = clearAllBtn;

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        updatePaletteStyles();
        updateIcons();
    });

    m_countLabel = new QLabel(this);

    toolbarLayout->addWidget(m_searchAgainButton);
    toolbarLayout->addWidget(m_removeButton);
    toolbarLayout->addWidget(m_clearAllButton);
    toolbarLayout->addStretch(1);
    toolbarLayout->addWidget(m_countLabel);
    rootLayout->addLayout(toolbarLayout);

    m_contentStack = new QStackedWidget(this);

    m_table = new QTableWidget(0, ColCount, m_contentStack);
    applyFluentTableWidgetStyle(m_table, qMax(36, fontMetrics().height() + 14));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSortingEnabled(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setMinimumSectionSize(56);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(ColQuery, QHeaderView::Stretch);
    m_table->setColumnWidth(ColCategory, 114);
    m_table->setColumnWidth(ColMetadataId, 118);
    m_table->setColumnWidth(ColResults, 80);
    m_table->setColumnWidth(ColTime, 152);
    m_contentStack->addWidget(m_table);

    m_emptyPage = new QWidget(m_contentStack);
    auto* emptyLayout = new QVBoxLayout(m_emptyPage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setSpacing(10);

    m_emptyIconLabel = new QLabel(m_emptyPage);
    m_emptyIconLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyIconLabel, 0, Qt::AlignCenter);

    auto* emptyTitle = new ElaText(m_emptyPage);
    emptyTitle->setTextPixelSize(16);
    emptyTitle->setIsBold(true);
    emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitleLabel = emptyTitle;
    emptyLayout->addWidget(m_emptyTitleLabel);

    m_emptyHintLabel = new QLabel(m_emptyPage);
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setWordWrap(true);
    m_emptyHintLabel->setMaximumWidth(400);
    emptyLayout->addWidget(m_emptyHintLabel, 0, Qt::AlignCenter);

    auto* resetFilterBtn = new ElaPushButton(m_emptyPage);
    resetFilterBtn->setVisible(false);
    m_emptyResetFilterButton = resetFilterBtn;
    emptyLayout->addWidget(m_emptyResetFilterButton, 0, Qt::AlignCenter);

    m_contentStack->addWidget(m_emptyPage);

    rootLayout->addWidget(m_contentStack, 1);

    QWidget::setTabOrder(m_filterEdit, m_searchAgainButton);
    QWidget::setTabOrder(m_searchAgainButton, m_removeButton);
    QWidget::setTabOrder(m_removeButton, m_clearAllButton);
    QWidget::setTabOrder(m_clearAllButton, m_table);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &HistoryWidget::applyFilter);
    connect(m_emptyResetFilterButton, &QPushButton::clicked, this, [this]() {
        m_filterEdit->clear();
        m_table->setFocus();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &HistoryWidget::updateActionStates);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*column*/) {
        if (row >= 0) {
            m_table->selectRow(row);
            triggerSearchForSelected();
        }
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &HistoryWidget::showContextMenu);

    connect(m_searchAgainButton, &QToolButton::clicked, this, &HistoryWidget::triggerSearchForSelected);
    connect(m_removeButton, &QToolButton::clicked, this, &HistoryWidget::removeSelectedEntry);
    connect(m_clearAllButton, &QToolButton::clicked, this, &HistoryWidget::clearAllHistory);

    auto* returnShortcut = new QShortcut(QKeySequence(Qt::Key_Return), m_table);
    returnShortcut->setContext(Qt::WidgetShortcut);
    connect(returnShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* enterShortcut = new QShortcut(QKeySequence(Qt::Key_Enter), m_table);
    enterShortcut->setContext(Qt::WidgetShortcut);
    connect(enterShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* menuShortcut = new QShortcut(QKeySequence(QStringLiteral("Shift+F10")), m_table);
    menuShortcut->setContext(Qt::WidgetShortcut);
    connect(menuShortcut, &QShortcut::activated, this, &HistoryWidget::openFocusedContextMenu);
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &HistoryWidget::removeSelectedEntry);

    updateIcons();
    updatePaletteStyles();
    retranslateUi();
    refresh();
}

void HistoryWidget::focusFilterInput() {
    if (m_filterEdit != nullptr) {
        m_filterEdit->setFocus(Qt::ShortcutFocusReason);
        m_filterEdit->selectAll();
    }
}

void HistoryWidget::refresh() {
    m_entries = m_repo.listHistory();
    m_entriesById.clear();
    m_entriesById.reserve(m_entries.size());
    for (const SearchHistoryEntry& entry : m_entries) {
        m_entriesById.insert(entry.id, entry);
    }

    const QColor mutedColor = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
    const QString dash = emDash();

    const bool sortingWasEnabled = m_table->isSortingEnabled();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_entries.size()));

    for (int row = 0; row < m_entries.size(); ++row) {
        const SearchHistoryEntry& entry = m_entries.at(row);

        auto* queryItem = new QTableWidgetItem(entry.rawQuery);
        queryItem->setData(kEntryIdRole, entry.id);
        queryItem->setToolTip(entry.rawQuery);
        queryItem->setData(Qt::AccessibleTextRole, entry.rawQuery);

        const QString catName = categoryDisplayName(entry.category);
        auto* categoryItem = new QTableWidgetItem(catName);
        categoryItem->setData(Qt::AccessibleTextRole, catName);

        const bool hasMeta = !entry.metadataId.isEmpty();
        auto* metadataItem = new QTableWidgetItem(hasMeta ? entry.metadataId : dash);
        if (!hasMeta) {
            metadataItem->setForeground(mutedColor);
        }
        metadataItem->setData(Qt::AccessibleTextRole, hasMeta ? entry.metadataId : tr("None"));

        auto* resultsItem = new Int64SortItem(QString::number(entry.resultCount), entry.resultCount);
        resultsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        resultsItem->setData(Qt::AccessibleTextRole, tr("%1 results").arg(entry.resultCount));

        const QString timeText = entry.searchedAt.isValid()
                                     ? entry.searchedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                     : dash;
        const qint64 timeKey = entry.searchedAt.isValid() ? entry.searchedAt.toMSecsSinceEpoch() : 0;
        auto* timeItem = new Int64SortItem(timeText, timeKey);
        timeItem->setForeground(mutedColor);
        timeItem->setData(Qt::AccessibleTextRole, entry.searchedAt.isValid() ? timeText : tr("Unknown time"));

        m_table->setItem(row, ColQuery, queryItem);
        m_table->setItem(row, ColCategory, categoryItem);
        m_table->setItem(row, ColMetadataId, metadataItem);
        m_table->setItem(row, ColResults, resultsItem);
        m_table->setItem(row, ColTime, timeItem);
    }

    m_table->setSortingEnabled(sortingWasEnabled);
    applyFilter();
    updateActionStates();
}

void HistoryWidget::retranslateUi() {
    m_filterEdit->setPlaceholderText(tr("Filter history..."));
    m_filterEdit->setAccessibleName(tr("Filter search history"));
    m_searchAgainButton->setText(tr("Search Again"));
    m_searchAgainButton->setAccessibleName(tr("Run selected search again"));
    m_removeButton->setText(tr("Remove"));
    m_removeButton->setAccessibleName(tr("Remove selected history item"));
    m_clearAllButton->setText(tr("Clear All"));
    m_clearAllButton->setAccessibleName(tr("Clear all search history"));
    m_emptyResetFilterButton->setText(tr("Reset Filter"));
    m_emptyResetFilterButton->setAccessibleName(tr("Reset history filter"));

    m_table->setAccessibleName(tr("Search history list"));
    m_table->setHorizontalHeaderLabels({tr("Query"), tr("Category"), tr("Metadata ID"), tr("Results"), tr("Time")});

    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
        QTableWidgetItem* categoryItem = m_table->item(row, ColCategory);
        if (queryItem == nullptr || categoryItem == nullptr) {
            continue;
        }
        const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
        const auto it = m_entriesById.constFind(id);
        if (it != m_entriesById.constEnd()) {
            const QString catName = categoryDisplayName(it.value().category);
            categoryItem->setText(catName);
            categoryItem->setData(Qt::AccessibleTextRole, catName);
        }
    }

    updateCountAndEmptyState();
}

void HistoryWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateIcons();
            updatePaletteStyles();
            break;
        case QEvent::FontChange:
            m_table->verticalHeader()->setDefaultSectionSize(qMax(36, fontMetrics().height() + 14));
            break;
        default:
            break;
        }
    }
    QWidget::changeEvent(event);
}

std::optional<SearchHistoryEntry> HistoryWidget::selectedEntry() const {
    const int row = m_table->currentRow();
    if (row < 0 || m_table->isRowHidden(row)) {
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

void HistoryWidget::applyFilter() {
    const QString needle = m_filterEdit->text().trimmed();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
        if (queryItem == nullptr) {
            m_table->setRowHidden(row, true);
            continue;
        }
        const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
        const auto it = m_entriesById.constFind(id);
        const bool visible = (it != m_entriesById.constEnd()) && matchesHistoryFilter(it.value(), needle);
        m_table->setRowHidden(row, !visible);
    }
    updateCountAndEmptyState();
    updateActionStates();
    if (!needle.isEmpty()) {
        announceAccessibility(m_countLabel, m_countLabel->text());
    }
}

void HistoryWidget::updateActionStates() {
    const bool hasSelection = selectedEntry().has_value();
    m_searchAgainButton->setEnabled(hasSelection);
    m_removeButton->setEnabled(hasSelection);
    m_clearAllButton->setEnabled(m_table->rowCount() > 0);
}

void HistoryWidget::updateCountAndEmptyState() {
    int visibleCount = 0;
    const int totalCount = m_table->rowCount();
    for (int row = 0; row < totalCount; ++row) {
        if (!m_table->isRowHidden(row)) {
            ++visibleCount;
        }
    }

    m_countLabel->setVisible(totalCount > 0);
    if (visibleCount == totalCount) {
        m_countLabel->setText(tr("%n history item(s)", "", totalCount));
    } else {
        m_countLabel->setText(tr("%1 of %2 history items").arg(visibleCount).arg(totalCount));
    }

    if (visibleCount > 0) {
        m_contentStack->setCurrentWidget(m_table);
    } else {
        const bool isFilteredEmpty = (totalCount > 0);
        m_emptyTitleLabel->setText(isFilteredEmpty ? tr("No matching history items") : tr("No search history"));
        if (m_emptyHintLabel != nullptr) {
            m_emptyHintLabel->setText(
                isFilteredEmpty
                    ? tr("Try clearing or shortening your filter keyword.")
                    : tr("Recent searches appear here. Double-click an item or press Enter to search again."));
        }
        m_emptyResetFilterButton->setVisible(isFilteredEmpty);
        m_contentStack->setCurrentWidget(m_emptyPage);
    }
}

void HistoryWidget::updateIcons() {
    if (auto* btn = qobject_cast<ElaToolButton*>(m_searchAgainButton)) {
        btn->setElaIcon(ElaIconType::MagnifyingGlass);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_removeButton)) {
        btn->setElaIcon(ElaIconType::Trash);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_clearAllButton)) {
        btn->setElaIcon(ElaIconType::Broom);
    }
    if (m_emptyIconLabel != nullptr) {
        const QColor muted = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
        m_emptyIconLabel->setPixmap(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::ClockRotateLeft, 34, muted).pixmap(34, 34));
    }
}

void HistoryWidget::updatePaletteStyles() {
    if (m_updatingPalette) {
        return;
    }
    m_updatingPalette = true;
    applyMutedPalette(m_countLabel);
    applyMutedPalette(m_emptyHintLabel);
    m_updatingPalette = false;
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

    const int currentRow = m_table->currentRow();
    qint64 nextSelectId = -1;
    for (int r = currentRow + 1; r < m_table->rowCount(); ++r) {
        if (!m_table->isRowHidden(r)) {
            if (const QTableWidgetItem* q = m_table->item(r, ColQuery); q != nullptr) {
                nextSelectId = q->data(kEntryIdRole).toLongLong();
                break;
            }
        }
    }
    if (nextSelectId < 0) {
        for (int r = currentRow - 1; r >= 0; --r) {
            if (!m_table->isRowHidden(r)) {
                if (const QTableWidgetItem* q = m_table->item(r, ColQuery); q != nullptr) {
                    nextSelectId = q->data(kEntryIdRole).toLongLong();
                    break;
                }
            }
        }
    }

    if (auto res = m_repo.removeHistory(entry->id); !res.has_value()) {
        const QString msg = tr("Failed to remove history entry: %1").arg(res.error());
        showErrorToast(this, tr("Search History"), msg);
        announceAccessibility(this, msg);
        return;
    }

    refresh();
    if (nextSelectId >= 0) {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (!m_table->isRowHidden(r)) {
                if (const QTableWidgetItem* q = m_table->item(r, ColQuery);
                    q != nullptr && q->data(kEntryIdRole).toLongLong() == nextSelectId) {
                    m_table->selectRow(r);
                    m_table->setCurrentCell(r, ColQuery);
                    break;
                }
            }
        }
    }
}

void HistoryWidget::clearAllHistory() {
    if (m_table->rowCount() == 0) {
        return;
    }

    if (!confirm(this, tr("Clear Search History"), tr("Are you sure you want to clear all search history?"),
                 tr("Clear"), tr("Cancel"), DialogTone::Destructive, false)) {
        return;
    }

    if (auto res = m_repo.clearHistory(); !res.has_value()) {
        const QString msg = tr("Failed to clear search history: %1").arg(res.error());
        showErrorToast(this, tr("Search History"), msg);
        announceAccessibility(this, msg);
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

    ElaMenu menu(this);
    QAction* searchAgainAction = menu.addElaIconAction(ElaIconType::MagnifyingGlass, tr("Search Again"));
    connect(searchAgainAction, &QAction::triggered, this, &HistoryWidget::triggerSearchForSelected);

    QAction* removeAction = menu.addElaIconAction(ElaIconType::Trash, tr("Remove"));
    connect(removeAction, &QAction::triggered, this, &HistoryWidget::removeSelectedEntry);

    menu.addSeparator();

    QAction* clearAllAction = menu.addElaIconAction(ElaIconType::Broom, tr("Clear All"));
    clearAllAction->setEnabled(m_table->rowCount() > 0);
    connect(clearAllAction, &QAction::triggered, this, &HistoryWidget::clearAllHistory);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void HistoryWidget::openFocusedContextMenu() {
    const int row = m_table->currentRow();
    if (row < 0 || m_table->isRowHidden(row)) {
        return;
    }
    const QModelIndex idx = m_table->model()->index(row, ColQuery);
    const QPoint pos = idx.isValid() ? m_table->visualRect(idx).center() : QPoint(16, 16);
    showContextMenu(pos);
}

} // namespace btsearcher

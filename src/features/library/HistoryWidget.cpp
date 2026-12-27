// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/HistoryWidget.h"

#include "shared/ui/FluentUiHelpers.h"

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
#include <QMessageBox>
#include <QPalette>
#include <QShortcut>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

#include <ElaIcon.h>
#include <ElaMenu.h>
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
    const QColor muted = ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus);
    pal.setColor(QPalette::Active, QPalette::WindowText, muted);
    pal.setColor(QPalette::Inactive, QPalette::WindowText, muted);
    label->setPalette(pal);
}

} // namespace

HistoryWidget::HistoryWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 12);
    rootLayout->setSpacing(10);

    auto* toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(6);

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

    QWidget::setTabOrder(m_searchAgainButton, m_removeButton);
    QWidget::setTabOrder(m_removeButton, m_clearAllButton);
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
    m_table->setAccessibleName(tr("Search history list"));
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

    m_contentStack->addWidget(m_emptyPage);

    rootLayout->addWidget(m_contentStack, 1);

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
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &HistoryWidget::removeSelectedEntry);

    updateIcons();
    updatePaletteStyles();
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
        auto* metadataItem =
            new QTableWidgetItem(entry.metadataId.isEmpty() ? QStringLiteral("\u2014") : entry.metadataId);

        auto* resultsItem = new Int64SortItem(QString::number(entry.resultCount), entry.resultCount);
        resultsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString timeText = entry.searchedAt.isValid()
                                     ? entry.searchedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                     : QStringLiteral("\u2014");
        const qint64 timeKey = entry.searchedAt.isValid() ? entry.searchedAt.toMSecsSinceEpoch() : 0;
        auto* timeItem = new Int64SortItem(timeText, timeKey);

        m_table->setItem(row, ColQuery, queryItem);
        m_table->setItem(row, ColCategory, categoryItem);
        m_table->setItem(row, ColMetadataId, metadataItem);
        m_table->setItem(row, ColResults, resultsItem);
        m_table->setItem(row, ColTime, timeItem);
    }

    m_table->setSortingEnabled(sortingWasEnabled);
    updateCountAndEmptyState();
    updateActionStates();
}

void HistoryWidget::retranslateUi() {
    m_searchAgainButton->setText(tr("Search Again"));
    m_removeButton->setText(tr("Remove"));
    m_clearAllButton->setText(tr("Clear All"));
    m_emptyTitleLabel->setText(tr("No search history"));
    if (m_emptyHintLabel != nullptr) {
        m_emptyHintLabel->setText(tr("Your recent searches will appear here for quick one-click re-runs."));
    }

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
            categoryItem->setText(categoryDisplayName(it.value().category));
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

void HistoryWidget::updateCountAndEmptyState() {
    const int count = m_table->rowCount();
    m_countLabel->setVisible(count > 0);
    m_countLabel->setText(tr("%n history item(s)", "", count));
    m_contentStack->setCurrentWidget(count > 0 ? static_cast<QWidget*>(m_table) : m_emptyPage);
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
        const QColor muted = ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus);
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

} // namespace btsearcher

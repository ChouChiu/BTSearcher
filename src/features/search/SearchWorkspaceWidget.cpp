// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchWorkspaceWidget.h"

#include "features/search/SearchResultsMenuBuilder.h"
#include "features/search/TorrentResultDelegate.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <ElaIcon.h>
#include <ElaMenu.h>
#include <ElaProgressBar.h>
#include <ElaPushButton.h>
#include <ElaTableView.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>
#include <ElaTreeView.h>

#include <algorithm>

namespace btsearcher {
namespace {

constexpr int kViewIndexTable = 0;
constexpr int kViewIndexGrouped = 1;
constexpr int kViewIndexEmpty = 2;

} // namespace

SearchWorkspaceWidget::SearchWorkspaceWidget(HttpClient& httpClient, QWidget* parent) : QWidget(parent) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 8);
    rootLayout->setSpacing(10);

    m_searchBar = new SearchBarWidget(this);
    rootLayout->addWidget(m_searchBar);

    auto* filterAndViewRow = new QHBoxLayout();
    filterAndViewRow->setContentsMargins(0, 0, 0, 0);
    filterAndViewRow->setSpacing(8);

    m_filterSortBar = new FilterSortBarWidget(this);
    filterAndViewRow->addWidget(m_filterSortBar, 1);

    auto* viewControlsHost = new QWidget(this);
    auto* viewControlsLayout = new QHBoxLayout(viewControlsHost);
    viewControlsLayout->setContentsMargins(0, 0, 0, 0);
    viewControlsLayout->setSpacing(4);

    m_viewModeButtonGroup = new QButtonGroup(this);
    m_viewModeButtonGroup->setExclusive(true);

    auto* listBtn = new ElaToolButton(this);
    listBtn->setCheckable(true);
    listBtn->setChecked(true);
    listBtn->setIsTransparent(true);
    listBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    listBtn->setAccessibleName(tr("List view"));
    m_listViewButton = listBtn;
    m_viewModeButtonGroup->addButton(m_listViewButton, 0);
    viewControlsLayout->addWidget(m_listViewButton);

    auto* groupedBtn = new ElaToolButton(this);
    groupedBtn->setCheckable(true);
    groupedBtn->setIsTransparent(true);
    groupedBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    groupedBtn->setAccessibleName(tr("Grouped view"));
    m_groupedViewButton = groupedBtn;
    m_viewModeButtonGroup->addButton(m_groupedViewButton, 1);
    viewControlsLayout->addWidget(m_groupedViewButton);

    auto* episodeOrderBtn = new ElaToolButton(this);
    episodeOrderBtn->setIsTransparent(true);
    episodeOrderBtn->setVisible(false);
    episodeOrderBtn->setAccessibleName(tr("Toggle episode order"));
    m_episodeOrderButton = episodeOrderBtn;
    viewControlsLayout->addWidget(m_episodeOrderButton);

    auto* expandAllBtn = new ElaToolButton(this);
    expandAllBtn->setIsTransparent(true);
    expandAllBtn->setVisible(false);
    expandAllBtn->setAccessibleName(tr("Expand all groups"));
    m_expandAllButton = expandAllBtn;
    viewControlsLayout->addWidget(m_expandAllButton);

    auto* collapseAllBtn = new ElaToolButton(this);
    collapseAllBtn->setIsTransparent(true);
    collapseAllBtn->setVisible(false);
    collapseAllBtn->setAccessibleName(tr("Collapse all groups"));
    m_collapseAllButton = collapseAllBtn;
    viewControlsLayout->addWidget(m_collapseAllButton);

    auto* columnsBtn = new ElaToolButton(this);
    columnsBtn->setIsTransparent(true);
    columnsBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    columnsBtn->setPopupMode(QToolButton::InstantPopup);
    columnsBtn->setAccessibleName(tr("Toggle visible columns"));
    auto* columnsMenu = new ElaMenu(columnsBtn);
    m_columnsMenu = columnsMenu;
    columnsBtn->setMenu(columnsMenu);
    m_columnsButton = columnsBtn;
    viewControlsLayout->addWidget(m_columnsButton);

    auto* detailBtn = new ElaToolButton(this);
    detailBtn->setCheckable(true);
    detailBtn->setChecked(true);
    detailBtn->setIsTransparent(true);
    detailBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    detailBtn->setAccessibleName(tr("Toggle detail panel"));
    m_detailPanelButton = detailBtn;
    viewControlsLayout->addWidget(m_detailPanelButton);

    filterAndViewRow->addWidget(viewControlsHost, 0, Qt::AlignTop);
    rootLayout->addLayout(filterAndViewRow);

    m_advancedFilterPanel = m_filterSortBar->detachFilterPanel(this);
    if (m_advancedFilterPanel != nullptr) {
        rootLayout->addWidget(m_advancedFilterPanel);
    }

    auto* statusStrip = new QHBoxLayout();
    statusStrip->setContentsMargins(2, 0, 2, 0);
    statusStrip->setSpacing(10);

    auto* progress = new ElaProgressBar(this);
    progress->setRange(0, 0);
    progress->setFixedWidth(120);
    progress->setFixedHeight(6);
    progress->setVisible(false);
    progress->setAccessibleName(tr("Search in progress"));
    m_progressBar = progress;
    statusStrip->addWidget(m_progressBar);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setForegroundRole(QPalette::PlaceholderText);
    statusStrip->addWidget(m_summaryLabel, 1);

    auto* statusBtn = new ElaToolButton(this);
    statusBtn->setIsTransparent(true);
    statusBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    statusBtn->setVisible(false);
    statusBtn->setAccessibleName(tr("View per-site search status"));
    m_siteStatusButton = statusBtn;
    statusStrip->addWidget(m_siteStatusButton);
    rootLayout->addLayout(statusStrip);

    m_tableModel = new TorrentTableModel(this);
    m_proxyModel = new TorrentProxyModel(this);
    m_proxyModel->setSourceModel(m_tableModel);
    m_groupedModel = new SubtitleGroupTreeModel(this);
    m_groupedModel->setSourceProxyModel(m_proxyModel);

    m_resultsSplitter = new QSplitter(Qt::Horizontal, this);
    m_resultsSplitter->setChildrenCollapsible(false);
    m_resultsSplitter->setHandleWidth(6);
    m_resultsSplitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: transparent; }"));

    m_resultsViewStack = new QStackedWidget(m_resultsSplitter);

    auto* tableView = new ElaTableView(m_resultsViewStack);
    tableView->setModel(m_proxyModel);
    tableView->setItemDelegate(new TorrentResultDelegate(tableView));
    tableView->setAccessibleName(tr("Search results table"));
    tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tableView->setAlternatingRowColors(true);
    tableView->setShowGrid(false);
    tableView->setSortingEnabled(true);
    tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    tableView->verticalHeader()->setVisible(false);
    tableView->verticalHeader()->setDefaultSectionSize(std::max(36, fontMetrics().height() + 14));
    tableView->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    tableView->horizontalHeader()->setStretchLastSection(false);
    tableView->horizontalHeader()->setMinimumSectionSize(52);
    tableView->horizontalHeader()->setSectionResizeMode(TorrentTableModel::ColTitle, QHeaderView::Stretch);
    tableView->setColumnWidth(TorrentTableModel::ColSite, 102);
    tableView->setColumnWidth(TorrentTableModel::ColVersion, 76);
    tableView->setColumnHidden(TorrentTableModel::ColVersion, true);
    tableView->setColumnWidth(TorrentTableModel::ColSize, 76);
    tableView->setColumnWidth(TorrentTableModel::ColSeeders, 74);
    tableView->setColumnWidth(TorrentTableModel::ColVideoQuality, 118);
    tableView->setColumnWidth(TorrentTableModel::ColAudioQuality, 84);
    tableView->setColumnHidden(TorrentTableModel::ColAudioQuality, true);
    tableView->setColumnWidth(TorrentTableModel::ColRating, 56);
    tableView->setColumnWidth(TorrentTableModel::ColUploadTime, 88);
    m_resultsTableView = tableView;
    m_resultsTableView->installEventFilter(this);
    m_resultsViewStack->addWidget(m_resultsTableView);

    auto* treeView = new ElaTreeView(m_resultsViewStack);
    treeView->setModel(m_groupedModel);
    treeView->setItemDelegate(new TorrentResultDelegate(treeView));
    treeView->setAccessibleName(tr("Grouped search results tree"));
    treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    treeView->setAlternatingRowColors(true);
    treeView->setUniformRowHeights(true);
    treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView->header()->setSectionResizeMode(QHeaderView::Interactive);
    treeView->header()->setStretchLastSection(false);
    treeView->header()->setMinimumSectionSize(52);
    treeView->header()->setSectionResizeMode(SubtitleGroupTreeModel::ColGroupOrTitle, QHeaderView::Stretch);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColEpisode, 72);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColSite, 102);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColSize, 76);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColSeeders, 74);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColVideoQuality, 118);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColAudioQuality, 84);
    treeView->setColumnHidden(SubtitleGroupTreeModel::ColAudioQuality, true);
    treeView->setColumnWidth(SubtitleGroupTreeModel::ColUploadTime, 88);
    treeView->setColumnHidden(SubtitleGroupTreeModel::ColUploadTime, true);
    m_groupedTreeView = treeView;
    m_groupedTreeView->installEventFilter(this);
    m_resultsViewStack->addWidget(m_groupedTreeView);

    m_emptyStatePage = new QWidget(m_resultsViewStack);
    auto* emptyLayout = new QVBoxLayout(m_emptyStatePage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setSpacing(10);
    emptyLayout->setContentsMargins(24, 24, 24, 24);

    m_emptyIconLabel = new QLabel(m_emptyStatePage);
    m_emptyIconLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyIconLabel, 0, Qt::AlignCenter);

    auto* emptyTitle = new ElaText(m_emptyStatePage);
    emptyTitle->setTextPixelSize(16);
    emptyTitle->setIsBold(true);
    emptyTitle->setWordWrap(true);
    emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitleLabel = emptyTitle;
    emptyLayout->addWidget(m_emptyTitleLabel);

    m_emptyHintLabel = new QLabel(m_emptyStatePage);
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setWordWrap(true);
    m_emptyHintLabel->setMaximumWidth(460);
    m_emptyHintLabel->setForegroundRole(QPalette::PlaceholderText);
    emptyLayout->addWidget(m_emptyHintLabel, 0, Qt::AlignCenter);

    auto* resetFilterBtn = new ElaPushButton(m_emptyStatePage);
    resetFilterBtn->setVisible(false);
    resetFilterBtn->setAccessibleName(tr("Reset filters"));
    m_emptyResetFilterButton = resetFilterBtn;
    emptyLayout->addWidget(m_emptyResetFilterButton, 0, Qt::AlignCenter);

    m_resultsViewStack->addWidget(m_emptyStatePage);
    m_resultsSplitter->addWidget(m_resultsViewStack);

    m_detailPanel = new DetailPanelWidget(httpClient, m_resultsSplitter);
    m_detailPanel->setMinimumWidth(290);
    m_resultsSplitter->addWidget(m_detailPanel);
    m_resultsSplitter->setStretchFactor(0, 3);
    m_resultsSplitter->setStretchFactor(1, 1);
    m_resultsSplitter->setSizes({920, 340});

    rootLayout->addWidget(m_resultsSplitter, 1);

    m_disclaimerBanner = new DisclaimerBanner(this);
    rootLayout->addWidget(m_disclaimerBanner);

    QWidget::setTabOrder(m_searchBar->lastFocusWidget(), m_filterSortBar->firstFocusWidget());
    QWidget::setTabOrder(m_filterSortBar->lastTopRowFocusWidget(), m_listViewButton);
    QWidget::setTabOrder(m_listViewButton, m_groupedViewButton);
    QWidget::setTabOrder(m_groupedViewButton, m_episodeOrderButton);
    QWidget::setTabOrder(m_episodeOrderButton, m_expandAllButton);
    QWidget::setTabOrder(m_expandAllButton, m_collapseAllButton);
    QWidget::setTabOrder(m_collapseAllButton, m_columnsButton);
    QWidget::setTabOrder(m_columnsButton, m_detailPanelButton);
    if (QWidget* firstFilterCtrl = m_filterSortBar->firstFilterPanelFocusWidget(); firstFilterCtrl != nullptr) {
        QWidget::setTabOrder(m_detailPanelButton, firstFilterCtrl);
        QWidget::setTabOrder(m_filterSortBar->lastFilterPanelFocusWidget(), m_siteStatusButton);
    } else {
        QWidget::setTabOrder(m_detailPanelButton, m_siteStatusButton);
    }
    QWidget::setTabOrder(m_siteStatusButton, m_resultsTableView);
    QWidget::setTabOrder(m_resultsTableView, m_groupedTreeView);
    QWidget::setTabOrder(m_groupedTreeView, m_detailPanel->firstFocusWidget());
    QWidget::setTabOrder(m_detailPanel->lastFocusWidget(), m_disclaimerBanner);

    setupConnections();
    updateIcons();
    updateResultsEmptyState();
    retranslateUi();
}

SearchBarWidget* SearchWorkspaceWidget::searchBar() const noexcept {
    return m_searchBar;
}

FilterSortBarWidget* SearchWorkspaceWidget::filterSortBar() const noexcept {
    return m_filterSortBar;
}

QTableView* SearchWorkspaceWidget::resultsTableView() const noexcept {
    return m_resultsTableView;
}

QTreeView* SearchWorkspaceWidget::groupedTreeView() const noexcept {
    return m_groupedTreeView;
}

TorrentTableModel* SearchWorkspaceWidget::tableModel() const noexcept {
    return m_tableModel;
}

TorrentProxyModel* SearchWorkspaceWidget::proxyModel() const noexcept {
    return m_proxyModel;
}

SubtitleGroupTreeModel* SearchWorkspaceWidget::groupedTreeModel() const noexcept {
    return m_groupedModel;
}

DetailPanelWidget* SearchWorkspaceWidget::detailPanel() const noexcept {
    return m_detailPanel;
}

DisclaimerBanner* SearchWorkspaceWidget::disclaimerBanner() const noexcept {
    return m_disclaimerBanner;
}

void SearchWorkspaceWidget::setSites(const QList<SiteConfig>& sites) {
    m_searchBar->setSites(sites);
    m_filterSortBar->setSites(sites);
}

void SearchWorkspaceWidget::setFavoriteIds(const QSet<QString>& favoriteIds) {
    m_tableModel->setFavoriteIds(favoriteIds);
    m_groupedModel->setFavoriteIds(favoriteIds);
    syncSelectionToDetailPanel();
}

void SearchWorkspaceWidget::setFavorite(const QString& id, bool isFavorite) {
    m_tableModel->setFavorite(id, isFavorite);
    m_groupedModel->setFavorite(id, isFavorite);
    if (const auto sel = selectedResult(); sel.has_value() && sel->id == id) {
        m_detailPanel->setFavoriteState(isFavorite);
    }
}

void SearchWorkspaceWidget::setGroupedViewEnabled(bool enabled) {
    m_groupedViewPreferred = enabled;
    {
        const QSignalBlocker b1(m_listViewButton);
        const QSignalBlocker b2(m_groupedViewButton);
        m_listViewButton->setChecked(!enabled);
        m_groupedViewButton->setChecked(enabled);
    }
    if (enabled) {
        m_groupedModel->rebuildNow();
        expandInitialGroupsIfCollapsed();
    }
    updateViewControlsVisibility();
    updateResultsEmptyState();
    syncSelectionToDetailPanel();
}

bool SearchWorkspaceWidget::isGroupedViewEnabled() const noexcept {
    return m_groupedViewPreferred;
}

void SearchWorkspaceWidget::setDetailPanelVisible(bool visible) {
    const bool focusWasInDetail =
        !visible && m_detailPanel != nullptr &&
        (m_detailPanel->hasFocus() ||
         (QApplication::focusWidget() != nullptr && m_detailPanel->isAncestorOf(QApplication::focusWidget())));
    if (!visible && !m_detailPanel->isHidden() && m_detailPanel->width() >= m_detailPanel->minimumWidth()) {
        m_lastValidSplitterState = m_resultsSplitter->saveState();
    }
    m_detailPanelPreferred = visible;
    {
        const QSignalBlocker blocker(m_detailPanelButton);
        m_detailPanelButton->setChecked(visible);
    }
    m_detailPanel->setVisible(visible);
    if (visible) {
        ensureDetailPanelSplitterWidth();
    } else if (focusWasInDetail) {
        if (m_groupedViewPreferred) {
            m_groupedTreeView->setFocus();
        } else {
            m_resultsTableView->setFocus();
        }
    }
}

bool SearchWorkspaceWidget::isDetailPanelVisible() const noexcept {
    return m_detailPanelPreferred;
}

void SearchWorkspaceWidget::setFilterBarVisible(bool visible) {
    m_filterBarPreferred = visible;
    m_filterSortBar->setVisible(visible);
}

bool SearchWorkspaceWidget::isFilterBarVisible() const noexcept {
    return m_filterBarPreferred;
}

void SearchWorkspaceWidget::beginSearchUi(const QString& query, Category category) {
    m_hasSearched = true;
    m_lastErrorCount = 0;
    m_searchBar->setQuery(query, category);
    m_searchBar->setSearching(true);
    m_tableModel->clear();
    m_detailPanel->setMetadataContext(std::nullopt);
    m_detailPanel->setResult(std::nullopt, false);
    m_progressBar->setVisible(true);
    m_siteStatusButton->setVisible(false);
    m_summaryLabel->setText(tr("Searching..."));
    updateResultsEmptyState();
}

void SearchWorkspaceWidget::appendProviderResults(const QList<TorrentResult>& results) {
    if (results.isEmpty()) {
        return;
    }
    m_tableModel->appendResults(results);
    if (m_groupedViewPreferred) {
        m_groupedModel->rebuildNow();
        expandInitialGroupsIfCollapsed();
    }
    updateResultsEmptyState();
}

void SearchWorkspaceWidget::updateMetadataContext(const std::optional<MetadataInfo>& info) {
    m_detailPanel->setMetadataContext(info);
}

void SearchWorkspaceWidget::updateResultItem(const TorrentResult& updated) {
    m_tableModel->updateResult(updated);
    if (m_groupedViewPreferred) {
        m_groupedModel->rebuildNow();
    }
    if (const auto sel = selectedResult(); sel.has_value() && sel->id == updated.id) {
        m_detailPanel->setResult(updated, m_tableModel->isFavorite(updated.id));
    }
}

void SearchWorkspaceWidget::finishSearchUi(int totalCount, int errorCount) {
    m_searchBar->setSearching(false);
    m_progressBar->setVisible(false);
    setStatusSummary(tr("%n result(s)", "", totalCount), errorCount);
    updateResultsEmptyState();
}

void SearchWorkspaceWidget::setStatusSummary(const QString& summaryText, int errorCount) {
    m_lastErrorCount = errorCount;
    m_summaryLabel->setText(summaryText);
    if (errorCount > 0) {
        m_siteStatusButton->setText(tr("%n site error(s)", "", errorCount));
        m_siteStatusButton->setVisible(true);
    } else if (m_hasSearched) {
        m_siteStatusButton->setText(tr("Site Status"));
        m_siteStatusButton->setVisible(true);
    } else {
        m_siteStatusButton->setVisible(false);
    }
    updateIcons();
}

void SearchWorkspaceWidget::clearResults() {
    m_tableModel->clear();
    m_detailPanel->setResult(std::nullopt, false);
    updateResultsEmptyState();
}

std::optional<TorrentResult> SearchWorkspaceWidget::selectedResult() const {
    if (m_groupedViewPreferred) {
        const QModelIndex current = m_groupedTreeView->currentIndex();
        if (current.isValid()) {
            return m_groupedModel->resultForIndex(current);
        }
        return std::nullopt;
    }

    const QModelIndex current = m_resultsTableView->currentIndex();
    if (!current.isValid()) {
        return std::nullopt;
    }
    const QVariant var = m_proxyModel->data(current.siblingAtColumn(0), TorrentTableModel::ResultRole);
    return var.canConvert<TorrentResult>() ? std::optional<TorrentResult>(var.value<TorrentResult>()) : std::nullopt;
}

QList<TorrentResult> SearchWorkspaceWidget::selectedResults() const {
    QList<TorrentResult> items;
    QSet<QString> seen;

    auto appendUnique = [&items, &seen](const TorrentResult& r) {
        const QString key = !r.id.isEmpty() ? r.id : r.title;
        if (!seen.contains(key)) {
            seen.insert(key);
            items.append(r);
        }
    };

    if (m_groupedViewPreferred) {
        const auto rows = m_groupedTreeView->selectionModel()->selectedRows(0);
        for (const QModelIndex& idx : rows) {
            if (m_groupedModel->isGroupIndex(idx)) {
                for (const TorrentResult& child : m_groupedModel->groupResults(idx)) {
                    appendUnique(child);
                }
            } else if (const auto r = m_groupedModel->resultForIndex(idx); r.has_value()) {
                appendUnique(*r);
            }
        }
        return items;
    }

    const auto rows = m_resultsTableView->selectionModel()->selectedRows(0);
    for (const QModelIndex& idx : rows) {
        const QVariant var = m_proxyModel->data(idx, TorrentTableModel::ResultRole);
        if (var.canConvert<TorrentResult>()) {
            appendUnique(var.value<TorrentResult>());
        }
    }
    if (items.isEmpty()) {
        if (const auto current = selectedResult(); current.has_value()) {
            appendUnique(*current);
        }
    }
    return items;
}

void SearchWorkspaceWidget::focusSearchInput() {
    if (m_searchBar != nullptr) {
        m_searchBar->focusSearchInput();
    }
}

void SearchWorkspaceWidget::focusFilterInput() {
    if (!m_filterBarPreferred) {
        setFilterBarVisible(true);
    }
    if (m_filterSortBar != nullptr) {
        m_filterSortBar->focusKeywordFilter();
    }
}

void SearchWorkspaceWidget::cycleFocusRegion(bool forward) {
    QList<QWidget*> regions;
    if (m_searchBar != nullptr) {
        regions.append(m_searchBar);
    }
    if (m_filterSortBar != nullptr && m_filterSortBar->isVisible()) {
        regions.append(m_filterSortBar);
    }
    QWidget* activeResults =
        m_groupedViewPreferred ? static_cast<QWidget*>(m_groupedTreeView) : static_cast<QWidget*>(m_resultsTableView);
    if (activeResults != nullptr && activeResults->isVisible()) {
        regions.append(activeResults);
    }
    if (m_detailPanel != nullptr && m_detailPanel->isVisible()) {
        regions.append(m_detailPanel);
    }
    if (regions.isEmpty()) {
        return;
    }

    QWidget* currentFocus = QApplication::focusWidget();
    int currentIdx = -1;
    if (currentFocus != nullptr) {
        for (int i = 0; i < regions.size(); ++i) {
            if (regions.at(i) == currentFocus || regions.at(i)->isAncestorOf(currentFocus)) {
                currentIdx = i;
                break;
            }
        }
    }

    const int count = regions.size();
    int nextIdx = 0;
    if (currentIdx >= 0) {
        nextIdx = forward ? (currentIdx + 1) % count : (currentIdx - 1 + count) % count;
    } else if (!forward) {
        nextIdx = count - 1;
    }

    QWidget* targetRegion = regions.at(nextIdx);
    if (targetRegion == nullptr) {
        return;
    }
    if (targetRegion == m_searchBar) {
        focusSearchInput();
    } else if (m_filterSortBar != nullptr && targetRegion == m_filterSortBar) {
        m_filterSortBar->focusKeywordFilter();
    } else if (m_detailPanel != nullptr && targetRegion == m_detailPanel) {
        if (QWidget* first = m_detailPanel->firstFocusWidget(); first != nullptr && first->isVisible()) {
            first->setFocus(Qt::TabFocusReason);
        } else {
            m_detailPanel->setFocus(Qt::TabFocusReason);
        }
    } else {
        targetRegion->setFocus(Qt::TabFocusReason);
    }
}

void SearchWorkspaceWidget::activateCurrentResult() {
    if (const auto item = selectedResult(); item.has_value()) {
        emit openClientRequested(*item);
    }
}

void SearchWorkspaceWidget::openFocusedContextMenu() {
    if (m_groupedViewPreferred && m_groupedTreeView->hasFocus()) {
        const QModelIndex idx = m_groupedTreeView->currentIndex();
        const QPoint pos = idx.isValid() ? m_groupedTreeView->visualRect(idx).center() : QPoint(16, 16);
        showGroupedContextMenu(pos);
    } else if (!m_groupedViewPreferred && m_resultsTableView->hasFocus()) {
        const QModelIndex idx = m_resultsTableView->currentIndex();
        const QPoint pos = idx.isValid() ? m_resultsTableView->visualRect(idx).center() : QPoint(16, 16);
        showResultsContextMenu(pos);
    }
}

SearchWorkspaceState SearchWorkspaceWidget::captureState() const {
    SearchWorkspaceState state;
    if (!m_detailPanel->isHidden() && m_detailPanel->width() >= m_detailPanel->minimumWidth()) {
        state.splitterState = m_resultsSplitter->saveState();
    } else {
        state.splitterState = m_lastValidSplitterState;
    }
    state.filterBarVisible = m_filterBarPreferred;
    state.filterBarExpanded = m_filterSortBar->isExpanded();
    state.detailPanelVisible = m_detailPanelPreferred;
    state.groupedViewEnabled = m_groupedViewPreferred;

    for (int col = 0; col < TorrentTableModel::ColCount; ++col) {
        state.tableColumnWidths.append(m_resultsTableView->columnWidth(col));
    }
    return state;
}

void SearchWorkspaceWidget::restoreState(const SearchWorkspaceState& state) {
    setFilterBarVisible(state.filterBarVisible);
    m_filterSortBar->setExpanded(state.filterBarExpanded);
    setGroupedViewEnabled(state.groupedViewEnabled);
    if (!state.splitterState.isEmpty()) {
        m_lastValidSplitterState = state.splitterState;
        m_resultsSplitter->restoreState(state.splitterState);
    }
    setDetailPanelVisible(state.detailPanelVisible);

    for (int col = 0; col < state.tableColumnWidths.size() && col < TorrentTableModel::ColCount; ++col) {
        if (col == TorrentTableModel::ColTitle) {
            continue;
        }
        const int w = state.tableColumnWidths.at(col);
        if (w >= 40 && w <= 600) {
            m_resultsTableView->setColumnWidth(col, w);
        }
    }
}

void SearchWorkspaceWidget::retranslateUi() {
    m_searchBar->retranslateUi();
    m_filterSortBar->retranslateUi();
    m_detailPanel->retranslateUi();
    m_disclaimerBanner->retranslateUi();
    m_tableModel->retranslateHeaders();
    m_groupedModel->retranslateHeaders();

    m_listViewButton->setText(tr("List"));
    m_groupedViewButton->setText(tr("By Group"));
    m_expandAllButton->setText(tr("Expand All"));
    m_collapseAllButton->setText(tr("Collapse All"));
    m_columnsButton->setToolTip(tr("Show or hide columns"));
    m_columnsButton->setAccessibleName(tr("Toggle visible columns"));
    m_detailPanelButton->setToolTip(tr("Show or hide detail panel (Ctrl+Shift+D)"));
    m_emptyResetFilterButton->setText(tr("Reset Filters"));

    updateEpisodeOrderButtonText();
    updateResultsEmptyState();
    if (m_lastErrorCount > 0) {
        m_siteStatusButton->setText(tr("%n site error(s)", "", m_lastErrorCount));
    } else if (m_hasSearched) {
        m_siteStatusButton->setText(tr("Site Status"));
    }
}

bool SearchWorkspaceWidget::eventFilter(QObject* watched, QEvent* event) {
    if ((watched == m_resultsTableView || watched == m_groupedTreeView) && event != nullptr &&
        event->type() == QEvent::KeyPress) {
        const auto* ke = static_cast<const QKeyEvent*>(event);
        if (ke->matches(QKeySequence::Copy)) {
            copySelectedResults();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SearchWorkspaceWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        if (event->type() == QEvent::LanguageChange) {
            retranslateUi();
        } else if (event->type() == QEvent::FontChange) {
            m_resultsTableView->verticalHeader()->setDefaultSectionSize(std::max(36, fontMetrics().height() + 14));
        } else if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange ||
                   event->type() == QEvent::ThemeChange) {
            updateIcons();
        }
    }
    QWidget::changeEvent(event);
}

void SearchWorkspaceWidget::setupConnections() {
    connect(m_searchBar, &SearchBarWidget::searchTriggered, this, &SearchWorkspaceWidget::searchRequested);
    connect(m_searchBar, &SearchBarWidget::cancelTriggered, this, &SearchWorkspaceWidget::cancelRequested);

    connect(m_filterSortBar, &FilterSortBarWidget::sortChanged, this,
            [this](TorrentProxyModel::SortField primary, Qt::SortOrder primaryOrder,
                   TorrentProxyModel::SortField secondary, Qt::SortOrder secondaryOrder) {
                m_proxyModel->setPrimarySort(primary, primaryOrder);
                m_proxyModel->setSecondarySort(secondary, secondaryOrder);
                if (m_groupedViewPreferred) {
                    m_groupedModel->rebuildNow();
                }
            });
    connect(m_filterSortBar, &FilterSortBarWidget::filterChanged, this,
            [this](const TorrentProxyModel::FilterCriteria& criteria) {
                m_proxyModel->setFilterCriteria(criteria);
                if (m_groupedViewPreferred) {
                    m_groupedModel->rebuildNow();
                }
                updateResultsEmptyState();
                const int rawRows = m_tableModel->rowCount();
                const int filteredRows = m_proxyModel->rowCount();
                if (rawRows > 0) {
                    announceAccessibility(this, filteredRows == 0
                                                    ? tr("No results match current filters")
                                                    : tr("%1 of %2 results shown").arg(filteredRows).arg(rawRows));
                }
            });

    connect(m_listViewButton, &QToolButton::clicked, this, [this]() { setGroupedViewEnabled(false); });
    connect(m_groupedViewButton, &QToolButton::clicked, this, [this]() { setGroupedViewEnabled(true); });
    connect(m_episodeOrderButton, &QToolButton::clicked, this, [this]() {
        const Qt::SortOrder next =
            (m_groupedModel->episodeSortOrder() == Qt::AscendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder;
        m_groupedModel->setEpisodeSortOrder(next);
        updateEpisodeOrderButtonText();
    });
    connect(m_expandAllButton, &QToolButton::clicked, m_groupedTreeView, &QTreeView::expandAll);
    connect(m_collapseAllButton, &QToolButton::clicked, m_groupedTreeView, &QTreeView::collapseAll);
    connect(m_columnsMenu, &QMenu::aboutToShow, this, &SearchWorkspaceWidget::rebuildColumnsMenu);
    connect(m_detailPanelButton, &QToolButton::toggled, this, &SearchWorkspaceWidget::setDetailPanelVisible);
    connect(m_siteStatusButton, &QToolButton::clicked, this, &SearchWorkspaceWidget::siteStatusRequested);
    connect(m_emptyResetFilterButton, &QPushButton::clicked, this, [this]() {
        m_filterSortBar->resetFilters();
        if (m_groupedViewPreferred) {
            m_groupedTreeView->setFocus();
        } else {
            m_resultsTableView->setFocus();
        }
    });

    connect(m_resultsTableView->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex&, const QModelIndex&) { syncSelectionToDetailPanel(); });
    connect(m_groupedTreeView->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex&, const QModelIndex&) { syncSelectionToDetailPanel(); });

    connect(m_resultsTableView, &QTableView::doubleClicked, this,
            [this](const QModelIndex&) { activateCurrentResult(); });
    connect(m_groupedTreeView, &QTreeView::doubleClicked, this, [this](const QModelIndex& idx) {
        if (!m_groupedModel->isGroupIndex(idx)) {
            activateCurrentResult();
        }
    });

    connect(m_resultsTableView, &QWidget::customContextMenuRequested, this,
            &SearchWorkspaceWidget::showResultsContextMenu);
    connect(m_groupedTreeView, &QWidget::customContextMenuRequested, this,
            &SearchWorkspaceWidget::showGroupedContextMenu);
    connect(m_resultsTableView->horizontalHeader(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showHeaderColumnsMenu(m_resultsTableView->horizontalHeader(), pos); });
    connect(m_groupedTreeView->header(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showHeaderColumnsMenu(m_groupedTreeView->header(), pos); });

    connect(m_detailPanel, &DetailPanelWidget::copyMagnetRequested, this, &SearchWorkspaceWidget::copyMagnetRequested);
    connect(m_detailPanel, &DetailPanelWidget::openClientRequested, this, &SearchWorkspaceWidget::openClientRequested);
    connect(m_detailPanel, &DetailPanelWidget::downloadTorrentRequested, this,
            &SearchWorkspaceWidget::downloadTorrentRequested);
    connect(m_detailPanel, &DetailPanelWidget::openDetailUrlRequested, this,
            &SearchWorkspaceWidget::openDetailUrlRequested);
    connect(m_detailPanel, &DetailPanelWidget::toggleFavoriteRequested, this,
            &SearchWorkspaceWidget::toggleFavoriteRequested);

    connect(m_proxyModel, &QAbstractItemModel::rowsInserted, this, &SearchWorkspaceWidget::updateResultsEmptyState);
    connect(m_proxyModel, &QAbstractItemModel::rowsRemoved, this, &SearchWorkspaceWidget::updateResultsEmptyState);
    connect(m_proxyModel, &QAbstractItemModel::modelReset, this, &SearchWorkspaceWidget::updateResultsEmptyState);
    connect(m_proxyModel, &QAbstractItemModel::layoutChanged, this, &SearchWorkspaceWidget::updateResultsEmptyState);

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { updateIcons(); });

    auto* tableCopy = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_resultsTableView);
    tableCopy->setContext(Qt::WidgetWithChildrenShortcut);
    connect(tableCopy, &QShortcut::activated, this, &SearchWorkspaceWidget::copySelectedResults);

    auto* treeCopy = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_groupedTreeView);
    treeCopy->setContext(Qt::WidgetWithChildrenShortcut);
    connect(treeCopy, &QShortcut::activated, this, &SearchWorkspaceWidget::copySelectedResults);

    auto* tableReturn = new QShortcut(QKeySequence(Qt::Key_Return), m_resultsTableView);
    tableReturn->setContext(Qt::WidgetShortcut);
    connect(tableReturn, &QShortcut::activated, this, &SearchWorkspaceWidget::activateCurrentResult);

    auto* tableEnter = new QShortcut(QKeySequence(Qt::Key_Enter), m_resultsTableView);
    tableEnter->setContext(Qt::WidgetShortcut);
    connect(tableEnter, &QShortcut::activated, this, &SearchWorkspaceWidget::activateCurrentResult);

    auto* treeReturn = new QShortcut(QKeySequence(Qt::Key_Return), m_groupedTreeView);
    treeReturn->setContext(Qt::WidgetShortcut);
    connect(treeReturn, &QShortcut::activated, this, &SearchWorkspaceWidget::activateCurrentResult);

    auto* treeEnter = new QShortcut(QKeySequence(Qt::Key_Enter), m_groupedTreeView);
    treeEnter->setContext(Qt::WidgetShortcut);
    connect(treeEnter, &QShortcut::activated, this, &SearchWorkspaceWidget::activateCurrentResult);

    auto* menuKey = new QShortcut(QKeySequence(QStringLiteral("Shift+F10")), this);
    menuKey->setContext(Qt::WidgetWithChildrenShortcut);
    connect(menuKey, &QShortcut::activated, this, &SearchWorkspaceWidget::openFocusedContextMenu);
}

void SearchWorkspaceWidget::syncSelectionToDetailPanel() {
    const auto item = selectedResult();
    if (!item.has_value()) {
        m_detailPanel->setResult(std::nullopt, false);
        return;
    }
    m_detailPanel->setResult(item, m_tableModel->isFavorite(item->id));
}

void SearchWorkspaceWidget::updateResultsEmptyState() {
    const int rawRows = m_tableModel->rowCount();
    const int filteredRows = m_proxyModel->rowCount();

    if (filteredRows > 0) {
        m_resultsViewStack->setCurrentIndex(m_groupedViewPreferred ? kViewIndexGrouped : kViewIndexTable);
        return;
    }

    m_resultsViewStack->setCurrentIndex(kViewIndexEmpty);
    const QColor muted = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
    if (rawRows > 0) {
        if (m_emptyIconLabel != nullptr) {
            m_emptyIconLabel->setPixmap(
                ElaIcon::getInstance()->getElaIcon(ElaIconType::FilterCircleXmark, 34, muted).pixmap(34, 34));
        }
        m_emptyTitleLabel->setText(tr("No results match current filters"));
        if (m_emptyHintLabel != nullptr) {
            m_emptyHintLabel->setText(tr("Try loosening your keyword, seeder, size, or quality filters."));
        }
        m_emptyResetFilterButton->setVisible(true);
    } else if (m_hasSearched) {
        if (m_emptyIconLabel != nullptr) {
            m_emptyIconLabel->setPixmap(
                ElaIcon::getInstance()->getElaIcon(ElaIconType::CircleInfo, 34, muted).pixmap(34, 34));
        }
        m_emptyTitleLabel->setText(tr("No results found"));
        if (m_emptyHintLabel != nullptr) {
            m_emptyHintLabel->setText(tr("Try another keyword, switch category, or check Site Status."));
        }
        m_emptyResetFilterButton->setVisible(false);
    } else {
        if (m_emptyIconLabel != nullptr) {
            m_emptyIconLabel->setPixmap(
                ElaIcon::getInstance()->getElaIcon(ElaIconType::MagnifyingGlass, 34, muted).pixmap(34, 34));
        }
        m_emptyTitleLabel->setText(tr("Search across public torrent indexers"));
        if (m_emptyHintLabel != nullptr) {
            m_emptyHintLabel->setText(tr("Enter keywords or paste an IMDb, TMDb, Douban, Bangumi, AniList, VNDB, "
                                         "TVMaze, Open Library, MangaDex, ISBN, Steam, or music link/ID."));
        }
        m_emptyResetFilterButton->setVisible(false);
    }
}

void SearchWorkspaceWidget::updateViewControlsVisibility() {
    m_episodeOrderButton->setVisible(m_groupedViewPreferred);
    m_expandAllButton->setVisible(m_groupedViewPreferred);
    m_collapseAllButton->setVisible(m_groupedViewPreferred);
}

void SearchWorkspaceWidget::ensureDetailPanelSplitterWidth() {
    if (!m_lastValidSplitterState.isEmpty()) {
        m_resultsSplitter->restoreState(m_lastValidSplitterState);
    }
    QList<int> sizes = m_resultsSplitter->sizes();
    if (sizes.size() == 2 && sizes.at(1) < m_detailPanel->minimumWidth()) {
        const int total = std::max(720, sizes.at(0) + sizes.at(1));
        const int right = std::max(m_detailPanel->minimumWidth(), total / 3);
        m_resultsSplitter->setSizes({std::max(360, total - right), right});
    }
}

void SearchWorkspaceWidget::expandInitialGroupsIfCollapsed() {
    const int groups = std::min(m_groupedModel->groupCount(), 3);
    for (int i = 0; i < groups; ++i) {
        m_groupedTreeView->expand(m_groupedModel->index(i, 0));
    }
}

void SearchWorkspaceWidget::updateEpisodeOrderButtonText() {
    if (m_groupedModel->episodeSortOrder() == Qt::AscendingOrder) {
        m_episodeOrderButton->setText(tr("Ep \u2191"));
        m_episodeOrderButton->setToolTip(tr("Episode order: ascending"));
    } else {
        m_episodeOrderButton->setText(tr("Ep \u2193"));
        m_episodeOrderButton->setToolTip(tr("Episode order: descending"));
    }
}

void SearchWorkspaceWidget::updateIcons() {
    if (auto* btn = qobject_cast<ElaToolButton*>(m_listViewButton)) {
        btn->setElaIcon(ElaIconType::List);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_groupedViewButton)) {
        btn->setElaIcon(ElaIconType::LayerGroup);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_columnsButton)) {
        btn->setElaIcon(ElaIconType::TableColumns);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_detailPanelButton)) {
        btn->setElaIcon(ElaIconType::Sidebar);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_siteStatusButton)) {
        btn->setElaIcon(m_lastErrorCount > 0 ? ElaIconType::TriangleExclamation : ElaIconType::CircleInfo);
    }
    updateResultsEmptyState();
}

void SearchWorkspaceWidget::copySelectedResults() {
    const QList<TorrentResult> items = selectedResults();
    if (items.size() > 1) {
        emit copyMagnetsBatchRequested(items, {});
    } else if (items.size() == 1) {
        emit copyMagnetRequested(items.first());
    }
}

void SearchWorkspaceWidget::rebuildColumnsMenu() {
    if (m_columnsMenu == nullptr) {
        return;
    }
    QHeaderView* header = m_groupedViewPreferred ? m_groupedTreeView->header() : m_resultsTableView->horizontalHeader();
    search_menus::populateColumnsMenu(*m_columnsMenu, header);
}

void SearchWorkspaceWidget::showHeaderColumnsMenu(QHeaderView* header, const QPoint& pos) {
    if (header == nullptr || header->model() == nullptr) {
        return;
    }
    ElaMenu menu(this);
    search_menus::populateColumnsMenu(menu, header);
    menu.exec(header->mapToGlobal(pos));
}

void SearchWorkspaceWidget::showResultsContextMenu(const QPoint& pos) {
    const QModelIndex idx = m_resultsTableView->indexAt(pos);
    if (idx.isValid() && !m_resultsTableView->selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
        m_resultsTableView->selectRow(idx.row());
    }
    const QList<TorrentResult> selected = selectedResults();
    if (selected.isEmpty()) {
        return;
    }

    ElaMenu menu(this);
    if (selected.size() > 1) {
        QAction* batchCopy =
            menu.addElaIconAction(ElaIconType::Magnet, tr("Copy %1 Magnet Links").arg(selected.size()));
        connect(batchCopy, &QAction::triggered, this,
                [this, selected]() { emit copyMagnetsBatchRequested(selected, {}); });
        menu.addSeparator();
    }
    populateItemContextMenu(menu, selected.first());
    menu.exec(m_resultsTableView->viewport()->mapToGlobal(pos));
}

void SearchWorkspaceWidget::showGroupedContextMenu(const QPoint& pos) {
    const QModelIndex idx = m_groupedTreeView->indexAt(pos);
    if (!idx.isValid()) {
        return;
    }
    m_groupedTreeView->setCurrentIndex(idx);

    ElaMenu menu(this);
    if (m_groupedModel->isGroupIndex(idx)) {
        const QList<TorrentResult> groupItems = m_groupedModel->groupResults(idx);
        const QString label = m_groupedModel->groupName(idx);
        QAction* batchCopy = menu.addElaIconAction(ElaIconType::Magnet,
                                                   tr("Copy All Magnet Links in Group (%1)").arg(groupItems.size()));
        connect(batchCopy, &QAction::triggered, this,
                [this, groupItems, label]() { emit copyMagnetsBatchRequested(groupItems, label); });
        menu.exec(m_groupedTreeView->viewport()->mapToGlobal(pos));
        return;
    }

    if (const auto item = m_groupedModel->resultForIndex(idx); item.has_value()) {
        populateItemContextMenu(menu, *item);
        menu.exec(m_groupedTreeView->viewport()->mapToGlobal(pos));
    }
}

void SearchWorkspaceWidget::populateItemContextMenu(QMenu& menu, const TorrentResult& item) {
    SearchItemMenuActions actions;
    actions.onCopyMagnet = [this](const TorrentResult& it) { emit copyMagnetRequested(it); };
    actions.onOpenClient = [this](const TorrentResult& it) { emit openClientRequested(it); };
    actions.onDownloadTorrent = [this](const TorrentResult& it) { emit downloadTorrentRequested(it); };
    actions.onOpenDetailUrl = [this](const TorrentResult& it) { emit openDetailUrlRequested(it); };
    actions.onToggleFavorite = [this](const TorrentResult& it) { emit toggleFavoriteRequested(it); };
    search_menus::populateItemContextMenu(menu, this, item, m_tableModel->isFavorite(item.id), actions);
}

} // namespace btsearcher

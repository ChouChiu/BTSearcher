// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/disclaimer/DisclaimerBanner.h"
#include "features/search/DetailPanelWidget.h"
#include "features/search/FilterSortBarWidget.h"
#include "features/search/SearchBarWidget.h"
#include "features/search/SubtitleGroupTreeModel.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"
#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/domain/SiteConfig.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HttpClient.h"

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>

class QButtonGroup;
class QEvent;
class QHeaderView;
class QLabel;
class QMenu;
class QPoint;
class QProgressBar;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTableView;
class QToolButton;
class QTreeView;

namespace btsearcher {

struct SearchWorkspaceState {
    QByteArray splitterState;
    QList<int> tableColumnWidths;
    bool filterBarVisible = true;
    bool filterBarExpanded = false;
    bool detailPanelVisible = true;
    bool groupedViewEnabled = false;
};

class SearchWorkspaceWidget : public QWidget {
    Q_OBJECT

public:
    explicit SearchWorkspaceWidget(HttpClient& httpClient, QWidget* parent = nullptr);

    [[nodiscard]] SearchBarWidget* searchBar() const noexcept;
    [[nodiscard]] FilterSortBarWidget* filterSortBar() const noexcept;
    [[nodiscard]] QTableView* resultsTableView() const noexcept;
    [[nodiscard]] QTreeView* groupedTreeView() const noexcept;
    [[nodiscard]] TorrentTableModel* tableModel() const noexcept;
    [[nodiscard]] TorrentProxyModel* proxyModel() const noexcept;
    [[nodiscard]] SubtitleGroupTreeModel* groupedTreeModel() const noexcept;
    [[nodiscard]] DetailPanelWidget* detailPanel() const noexcept;
    [[nodiscard]] DisclaimerBanner* disclaimerBanner() const noexcept;

    void setSites(const QList<SiteConfig>& sites);
    void setFavoriteIds(const QSet<QString>& favoriteIds);
    void setFavorite(const QString& id, bool isFavorite);

    void setGroupedViewEnabled(bool enabled);
    [[nodiscard]] bool isGroupedViewEnabled() const noexcept;
    void setDetailPanelVisible(bool visible);
    [[nodiscard]] bool isDetailPanelVisible() const noexcept;
    void setFilterBarVisible(bool visible);
    [[nodiscard]] bool isFilterBarVisible() const noexcept;

    void beginSearchUi(const QString& query, Category category);
    void appendProviderResults(const QList<TorrentResult>& results);
    void updateMetadataContext(const std::optional<MetadataInfo>& info);
    void updateResultItem(const TorrentResult& updated);
    void finishSearchUi(int totalCount, int errorCount);
    void setStatusSummary(const QString& summaryText, int errorCount);
    void clearResults();

    [[nodiscard]] std::optional<TorrentResult> selectedResult() const;
    [[nodiscard]] QList<TorrentResult> selectedResults() const;

    void focusSearchInput();
    void focusFilterInput();
    void cycleFocusRegion(bool forward = true);
    void activateCurrentResult();
    void openFocusedContextMenu();

    [[nodiscard]] SearchWorkspaceState captureState() const;
    void restoreState(const SearchWorkspaceState& state);

    void retranslateUi();
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void searchRequested(const QString& rawQuery, Category category, const QStringList& providerIds);
    void cancelRequested();
    void copyMagnetRequested(const TorrentResult& item);
    void copyMagnetsBatchRequested(const QList<TorrentResult>& items, const QString& groupLabel);
    void openClientRequested(const TorrentResult& item);
    void downloadTorrentRequested(const TorrentResult& item);
    void openDetailUrlRequested(const TorrentResult& item);
    void toggleFavoriteRequested(const TorrentResult& item);
    void siteStatusRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void setupConnections();
    void syncSelectionToDetailPanel();
    void updateResultsEmptyState();
    void updateViewControlsVisibility();
    void ensureDetailPanelSplitterWidth();
    void expandInitialGroupsIfCollapsed();
    void updateEpisodeOrderButtonText();
    void updateIcons();
    void copySelectedResults();
    void rebuildColumnsMenu();
    void showHeaderColumnsMenu(QHeaderView* header, const QPoint& pos);
    void showResultsContextMenu(const QPoint& pos);
    void showGroupedContextMenu(const QPoint& pos);
    void populateItemContextMenu(QMenu& menu, const TorrentResult& item);

    SearchBarWidget* m_searchBar = nullptr;
    FilterSortBarWidget* m_filterSortBar = nullptr;
    QButtonGroup* m_viewModeButtonGroup = nullptr;
    QToolButton* m_listViewButton = nullptr;
    QToolButton* m_groupedViewButton = nullptr;
    QToolButton* m_episodeOrderButton = nullptr;
    QToolButton* m_expandAllButton = nullptr;
    QToolButton* m_collapseAllButton = nullptr;
    QToolButton* m_columnsButton = nullptr;
    QMenu* m_columnsMenu = nullptr;
    QToolButton* m_detailPanelButton = nullptr;
    QWidget* m_advancedFilterPanel = nullptr;

    QProgressBar* m_progressBar = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QToolButton* m_siteStatusButton = nullptr;

    QSplitter* m_resultsSplitter = nullptr;
    QStackedWidget* m_resultsViewStack = nullptr;
    QTableView* m_resultsTableView = nullptr;
    QTreeView* m_groupedTreeView = nullptr;
    QWidget* m_emptyStatePage = nullptr;
    QLabel* m_emptyIconLabel = nullptr;
    QLabel* m_emptyTitleLabel = nullptr;
    QLabel* m_emptyHintLabel = nullptr;
    QPushButton* m_emptyResetFilterButton = nullptr;

    TorrentTableModel* m_tableModel = nullptr;
    TorrentProxyModel* m_proxyModel = nullptr;
    SubtitleGroupTreeModel* m_groupedModel = nullptr;
    DetailPanelWidget* m_detailPanel = nullptr;
    DisclaimerBanner* m_disclaimerBanner = nullptr;

    QByteArray m_lastValidSplitterState;
    bool m_groupedViewPreferred = false;
    bool m_detailPanelPreferred = true;
    bool m_filterBarPreferred = true;
    bool m_hasSearched = false;
    int m_lastErrorCount = 0;
};

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "app/AppContext.h"
#include "app/TorrentActionController.h"
#include "app/UiStateStore.h"
#include "features/disclaimer/DisclaimerBanner.h"
#include "features/library/FavoritesWidget.h"
#include "features/library/HistoryWidget.h"
#include "features/search/DetailPanelWidget.h"
#include "features/search/FilterSortBarWidget.h"
#include "features/search/SearchBarWidget.h"
#include "features/search/SubtitleGroupTreeModel.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"
#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/domain/TorrentResult.h"

#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QTranslator>

#include <optional>

class QAction;
class QActionGroup;
class QButtonGroup;
class QCloseEvent;
class QEvent;
class QFrame;
class QHeaderView;
class QLabel;
class QMenu;
class QPoint;
class QProgressBar;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTableView;
class QTabWidget;
class QToolButton;
class QTreeView;
class QWidget;

namespace btsearcher {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(AppContext& context, QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] SearchBarWidget* searchBar() const noexcept;
    [[nodiscard]] FilterSortBarWidget* filterSortBar() const noexcept;
    [[nodiscard]] QTableView* resultsTableView() const noexcept;
    [[nodiscard]] QTreeView* groupedTreeView() const noexcept;
    [[nodiscard]] TorrentTableModel* tableModel() const noexcept;
    [[nodiscard]] TorrentProxyModel* proxyModel() const noexcept;
    [[nodiscard]] SubtitleGroupTreeModel* groupedTreeModel() const noexcept;
    [[nodiscard]] DetailPanelWidget* detailPanel() const noexcept;
    [[nodiscard]] DisclaimerBanner* disclaimerBanner() const noexcept;
    [[nodiscard]] QTabWidget* tabWidget() const noexcept;
    [[nodiscard]] FavoritesWidget* favoritesWidget() const noexcept;
    [[nodiscard]] HistoryWidget* historyWidget() const noexcept;

    void setGroupedViewEnabled(bool enabled);
    [[nodiscard]] bool isGroupedViewEnabled() const noexcept;

    bool switchLanguage(const QString& langCode);
    void applyTheme(const QString& themeName);
    void retranslateUi();

    void showShortcutsDialog();
    void saveUiState();

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    struct ProviderStatusEntry {
        QString status;
        bool isError = false;
    };

    void setupMenus();
    void setupCentralUi();
    void setupConnections();
    void setupShortcuts();
    void restoreUiState();

    [[nodiscard]] std::optional<TorrentResult> selectedSearchResult() const;
    [[nodiscard]] QList<TorrentResult> selectedSearchResults() const;
    void syncSelectionToDetailPanel();
    void updateResultsEmptyState();
    void updateDetailPanelVisibility();
    void ensureDetailPanelSplitterWidth();
    void updateViewControlsVisibility();
    void updateIcons();
    void showHeaderColumnsMenu(QHeaderView* header, const QPoint& pos);
    void showResultsContextMenu(const QPoint& pos);
    void showGroupedContextMenu(const QPoint& pos);
    void populateItemContextMenu(QMenu& menu, const TorrentResult& item);
    void expandInitialGroupsIfCollapsed();
    void updateEpisodeOrderButtonText();
    void activateCurrentResult();

    void startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds);
    void openSettingsDialog(int initialTabIndex = -1);
    void showSiteStatusDialog();

    void setStatusAnnouncement(const QString& message);
    void updateStatusSummary();
    void updateErrorBanner();
    void updateErrorBannerPalette();
    [[nodiscard]] QString providerDisplayName(const QString& providerId) const;
    void updateThemeMenuSelection(const QString& themeName);
    void updateLanguageMenuSelection(const QString& langCode);

    AppContext& m_context;
    UiStateStore m_uiStateStore;
    TorrentActionController* m_actionController = nullptr;
    QTranslator m_translator;
    bool m_translatorInstalled = false;
    QString m_currentLanguage;
    QString m_currentTheme;
    bool m_groupedViewPreferred = false;
    bool m_detailPanelPreferred = true;
    bool m_hasSearched = false;

    // Menus & Actions
    QMenu* m_fileMenu = nullptr;
    QAction* m_focusSearchAction = nullptr;
    QAction* m_focusFilterAction = nullptr;
    QAction* m_refreshSearchAction = nullptr;
    QAction* m_cancelSearchAction = nullptr;
    QAction* m_quitAction = nullptr;

    QMenu* m_viewMenu = nullptr;
    QAction* m_toggleFilterBarAction = nullptr;
    QAction* m_toggleDetailPanelAction = nullptr;
    QAction* m_toggleGroupedViewAction = nullptr;
    QMenu* m_themeMenu = nullptr;
    QActionGroup* m_themeActionGroup = nullptr;
    QAction* m_themeSystemAction = nullptr;
    QAction* m_themeLightAction = nullptr;
    QAction* m_themeDarkAction = nullptr;
    QMenu* m_languageMenu = nullptr;
    QActionGroup* m_languageActionGroup = nullptr;
    QAction* m_langZhAction = nullptr;
    QAction* m_langEnAction = nullptr;

    QMenu* m_toolsMenu = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_clearCacheAction = nullptr;

    QMenu* m_helpMenu = nullptr;
    QAction* m_shortcutsAction = nullptr;
    QAction* m_disclaimerAction = nullptr;
    QAction* m_aboutAction = nullptr;

    // Central widgets & models
    SearchBarWidget* m_searchBar = nullptr;
    FilterSortBarWidget* m_filterSortBar = nullptr;
    QTabWidget* m_tabWidget = nullptr;
    QFrame* m_errorBanner = nullptr;
    QLabel* m_errorBannerIcon = nullptr;
    QLabel* m_errorBannerLabel = nullptr;
    QPushButton* m_errorDetailsButton = nullptr;
    QToolButton* m_errorCloseButton = nullptr;
    QWidget* m_viewControlsWidget = nullptr;
    QButtonGroup* m_viewModeButtonGroup = nullptr;
    QToolButton* m_listViewButton = nullptr;
    QToolButton* m_groupedViewButton = nullptr;
    QToolButton* m_episodeOrderButton = nullptr;
    QToolButton* m_expandAllButton = nullptr;
    QToolButton* m_collapseAllButton = nullptr;
    QToolButton* m_detailPanelButton = nullptr;
    QByteArray m_lastValidSplitterState;
    QSplitter* m_resultsSplitter = nullptr;
    QStackedWidget* m_resultsViewStack = nullptr;
    QTableView* m_resultsTableView = nullptr;
    QTreeView* m_groupedTreeView = nullptr;
    QWidget* m_emptyStatePage = nullptr;
    QLabel* m_emptyTitleLabel = nullptr;
    QLabel* m_emptySubtitleLabel = nullptr;
    QPushButton* m_emptyResetFilterButton = nullptr;
    TorrentTableModel* m_tableModel = nullptr;
    TorrentProxyModel* m_proxyModel = nullptr;
    SubtitleGroupTreeModel* m_groupedModel = nullptr;
    DetailPanelWidget* m_detailPanel = nullptr;
    FavoritesWidget* m_favoritesWidget = nullptr;
    HistoryWidget* m_historyWidget = nullptr;
    DisclaimerBanner* m_disclaimerBanner = nullptr;

    // Status bar widgets
    QLabel* m_statusMessageLabel = nullptr;
    QProgressBar* m_statusProgressBar = nullptr;
    QLabel* m_statusCountLabel = nullptr;
    QToolButton* m_statusErrorButton = nullptr;

    // Active search state
    bool m_errorBannerDismissed = false;
    bool m_updatingErrorPalette = false;
    QString m_activeQuery;
    Category m_activeCategory = Category::All;
    QString m_activeMetadataId;
    std::optional<MetadataInfo> m_activeMetadata;
    QMap<QString, ProviderStatusEntry> m_providerStatuses;
};

} // namespace btsearcher

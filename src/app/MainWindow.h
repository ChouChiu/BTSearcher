// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "app/AppContext.h"
#include "features/disclaimer/DisclaimerBanner.h"
#include "features/library/FavoritesWidget.h"
#include "features/library/HistoryWidget.h"
#include "features/search/DetailPanelWidget.h"
#include "features/search/FilterSortBarWidget.h"
#include "features/search/SearchBarWidget.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"
#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/domain/TorrentResult.h"

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QTranslator>

#include <optional>

class QAction;
class QActionGroup;
class QEvent;
class QFrame;
class QLabel;
class QMenu;
class QPoint;
class QPushButton;
class QSplitter;
class QTableView;
class QTabWidget;
class QToolButton;

namespace btsearcher {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(AppContext& context, QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] SearchBarWidget* searchBar() const noexcept;
    [[nodiscard]] FilterSortBarWidget* filterSortBar() const noexcept;
    [[nodiscard]] QTableView* resultsTableView() const noexcept;
    [[nodiscard]] TorrentTableModel* tableModel() const noexcept;
    [[nodiscard]] TorrentProxyModel* proxyModel() const noexcept;
    [[nodiscard]] DetailPanelWidget* detailPanel() const noexcept;
    [[nodiscard]] DisclaimerBanner* disclaimerBanner() const noexcept;
    [[nodiscard]] QTabWidget* tabWidget() const noexcept;
    [[nodiscard]] FavoritesWidget* favoritesWidget() const noexcept;
    [[nodiscard]] HistoryWidget* historyWidget() const noexcept;

    bool switchLanguage(const QString& langCode);
    void applyTheme(const QString& themeName);
    void retranslateUi();

protected:
    void changeEvent(QEvent* event) override;

private:
    struct ProviderStatusEntry {
        QString status;
        bool isError = false;
    };

    void setupMenus();
    void setupCentralUi();
    void setupConnections();
    void setupShortcuts();

    [[nodiscard]] std::optional<TorrentResult> selectedSearchResult() const;
    void syncSelectionToDetailPanel();
    void showResultsContextMenu(const QPoint& pos);

    void startSearch(
        const QString& rawQuery,
        Category category,
        const QStringList& selectedProviderIds
    );
    void openSettingsDialog(int initialTabIndex = -1);

    void handleCopyMagnet(const TorrentResult& item);
    void handleOpenClient(const TorrentResult& item);
    void handleDownloadTorrent(const TorrentResult& item);
    void handleOpenDetailUrl(const TorrentResult& item);
    void handleToggleFavorite(const TorrentResult& item);

    void executeCopyMagnet(const TorrentResult& item);
    void executeOpenClient(const TorrentResult& item);
    void executeDownloadTorrent(const TorrentResult& item);

    void updateStatusSummary();
    void updateErrorBanner();
    void updateErrorBannerPalette();
    void showSiteStatusDialog();
    [[nodiscard]] QString providerDisplayName(const QString& providerId) const;
    void updateThemeMenuSelection(const QString& themeName);
    void updateLanguageMenuSelection(const QString& langCode);

    AppContext& m_context;
    QTranslator m_translator;
    bool m_translatorInstalled = false;
    QString m_currentLanguage;
    QString m_currentTheme;

    // Menus & Actions
    QMenu* m_fileMenu = nullptr;
    QAction* m_focusSearchAction = nullptr;
    QAction* m_cancelSearchAction = nullptr;
    QAction* m_quitAction = nullptr;

    QMenu* m_viewMenu = nullptr;
    QAction* m_toggleFilterBarAction = nullptr;
    QAction* m_toggleDetailPanelAction = nullptr;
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
    QAction* m_rutrackerLoginAction = nullptr;
    QAction* m_clearCacheAction = nullptr;

    QMenu* m_helpMenu = nullptr;
    QAction* m_disclaimerAction = nullptr;
    QAction* m_aboutAction = nullptr;

    // Central widgets & models
    SearchBarWidget* m_searchBar = nullptr;
    FilterSortBarWidget* m_filterSortBar = nullptr;
    QTabWidget* m_tabWidget = nullptr;
    QFrame* m_errorBanner = nullptr;
    QLabel* m_errorBannerIcon = nullptr;
    QLabel* m_errorBannerLabel = nullptr;
    QPushButton* m_errorAuthButton = nullptr;
    QPushButton* m_errorDetailsButton = nullptr;
    QToolButton* m_errorCloseButton = nullptr;
    QSplitter* m_resultsSplitter = nullptr;
    QTableView* m_resultsTableView = nullptr;
    TorrentTableModel* m_tableModel = nullptr;
    TorrentProxyModel* m_proxyModel = nullptr;
    DetailPanelWidget* m_detailPanel = nullptr;
    FavoritesWidget* m_favoritesWidget = nullptr;
    HistoryWidget* m_historyWidget = nullptr;
    DisclaimerBanner* m_disclaimerBanner = nullptr;

    // Status bar widgets
    QLabel* m_statusMessageLabel = nullptr;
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

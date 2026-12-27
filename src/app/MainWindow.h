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
#include "features/search/SearchWorkspaceWidget.h"
#include "features/search/SubtitleGroupTreeModel.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"
#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/domain/TorrentResult.h"

#include <QMap>
#include <QString>
#include <QTranslator>

#include <ElaWindow.h>

#include <optional>

class QCloseEvent;
class QEvent;
class QTableView;
class QTreeView;

namespace btsearcher {

class MainWindow : public ElaWindow {
    Q_OBJECT

public:
    explicit MainWindow(AppContext& context, QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] SearchWorkspaceWidget* searchWorkspace() const noexcept;
    [[nodiscard]] SearchBarWidget* searchBar() const noexcept;
    [[nodiscard]] FilterSortBarWidget* filterSortBar() const noexcept;
    [[nodiscard]] QTableView* resultsTableView() const noexcept;
    [[nodiscard]] QTreeView* groupedTreeView() const noexcept;
    [[nodiscard]] TorrentTableModel* tableModel() const noexcept;
    [[nodiscard]] TorrentProxyModel* proxyModel() const noexcept;
    [[nodiscard]] SubtitleGroupTreeModel* groupedTreeModel() const noexcept;
    [[nodiscard]] DetailPanelWidget* detailPanel() const noexcept;
    [[nodiscard]] DisclaimerBanner* disclaimerBanner() const noexcept;
    [[nodiscard]] FavoritesWidget* favoritesWidget() const noexcept;
    [[nodiscard]] HistoryWidget* historyWidget() const noexcept;

    void setGroupedViewEnabled(bool enabled);
    [[nodiscard]] bool isGroupedViewEnabled() const noexcept;

    void navigateToSearch();
    void navigateToFavorites();
    void navigateToHistory();

    bool switchLanguage(const QString& langCode);
    void applyTheme(const QString& themeName);
    void retranslateUi();

    void openSettingsDialog(int initialTabIndex = -1);
    void showShortcutsDialog();
    void showAboutDialog();
    void saveUiState();

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    struct ProviderStatusEntry {
        QString status;
        bool isError = false;
    };

    void setupNavigation();
    void setupConnections();
    void setupShortcuts();
    void restoreUiState();

    void startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds);
    void showSiteStatusDialog();
    void notifyStatus(const QString& message, bool isError = false);
    [[nodiscard]] QString providerDisplayName(const QString& providerId) const;
    [[nodiscard]] int currentErrorCount() const;

    AppContext& m_context;
    UiStateStore m_uiStateStore;
    TorrentActionController* m_actionController = nullptr;
    QTranslator m_translator;
    bool m_translatorInstalled = false;
    QString m_currentLanguage;
    QString m_currentTheme;
    bool m_applyingTheme = false;

    SearchWorkspaceWidget* m_searchWorkspace = nullptr;
    FavoritesWidget* m_favoritesWidget = nullptr;
    HistoryWidget* m_historyWidget = nullptr;

    QString m_searchPageKey;
    QString m_favoritesPageKey;
    QString m_historyPageKey;
    QString m_settingsFooterKey;
    QString m_shortcutsFooterKey;
    QString m_aboutFooterKey;

    QString m_activeQuery;
    Category m_activeCategory = Category::All;
    QString m_activeMetadataId;
    std::optional<MetadataInfo> m_activeMetadata;
    QMap<QString, ProviderStatusEntry> m_providerStatuses;
};

} // namespace btsearcher

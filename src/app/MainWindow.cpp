// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/MainWindow.h"

#include "app/AboutDialog.h"
#include "app/AccessibilityHelper.h"
#include "app/ShortcutsDialog.h"
#include "app/SiteStatusDialog.h"
#include "app/ThemeManager.h"
#include "features/settings/SettingsDialog.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QSet>
#include <QShortcut>
#include <QStyleHints>

#include <ElaMessageBar.h>
#include <ElaTheme.h>

#include <utility>

namespace btsearcher {

MainWindow::MainWindow(AppContext& context, QWidget* parent)
    : ElaWindow(parent), m_context(context), m_uiStateStore(context.settingsIniPath()) {
    ThemeManager::ensureResourcesInitialized();

    setWindowTitle(QStringLiteral("BTSearcher"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));
    setAccessibleName(tr("BTSearcher Main Window"));
    setMinimumSize(1020, 680);
    resize(1280, 800);

    setUserInfoCardVisible(false);
    setIsAllowPageOpenInNewWindow(false);
    setNavigationBarDisplayMode(ElaNavigationType::Auto);
    setNavigationBarWidth(190);
    setWindowButtonFlags(ElaAppBarType::NavigationButtonHint | ElaAppBarType::ThemeChangeButtonHint |
                         ElaAppBarType::MinimizeButtonHint | ElaAppBarType::MaximizeButtonHint |
                         ElaAppBarType::CloseButtonHint);

    m_actionController = new TorrentActionController(m_context, this, this);

    setupNavigation();
    setupConnections();
    setupShortcuts();

    const AppSettings initialSettings = m_context.settings();
    switchLanguage(initialSettings.language);
    applyTheme(initialSettings.theme);

    m_searchWorkspace->setSites(m_context.allConfiguredSites());
    m_favoritesWidget->refresh();
    m_historyWidget->refresh();
    {
        QSet<QString> ids;
        for (const TorrentResult& fav : m_context.libraryRepository().listFavorites()) {
            ids.insert(fav.id);
        }
        m_searchWorkspace->setFavoriteIds(ids);
    }

    restoreUiState();

    if (const QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            if (m_currentTheme == QLatin1String("system")) {
                applyTheme(QStringLiteral("system"));
            }
        });
    }
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode mode) {
        if (m_applyingTheme) {
            return;
        }
        const QString target = (mode == ElaThemeType::Dark) ? QStringLiteral("dark") : QStringLiteral("light");
        if (m_currentTheme != target) {
            AppSettings updated = m_context.settings();
            if (updated.theme.toLower() != target) {
                updated.theme = target;
                m_context.settingsService().save(updated);
                m_context.applySettings(updated);
            }
            applyTheme(target);
        }
    });

    AccessibilityHelper::configureAppBarButtons(this);
}

MainWindow::~MainWindow() = default;

SearchWorkspaceWidget* MainWindow::searchWorkspace() const noexcept {
    return m_searchWorkspace;
}

SearchBarWidget* MainWindow::searchBar() const noexcept {
    return m_searchWorkspace->searchBar();
}

FilterSortBarWidget* MainWindow::filterSortBar() const noexcept {
    return m_searchWorkspace->filterSortBar();
}

QTableView* MainWindow::resultsTableView() const noexcept {
    return m_searchWorkspace->resultsTableView();
}

QTreeView* MainWindow::groupedTreeView() const noexcept {
    return m_searchWorkspace->groupedTreeView();
}

TorrentTableModel* MainWindow::tableModel() const noexcept {
    return m_searchWorkspace->tableModel();
}

TorrentProxyModel* MainWindow::proxyModel() const noexcept {
    return m_searchWorkspace->proxyModel();
}

SubtitleGroupTreeModel* MainWindow::groupedTreeModel() const noexcept {
    return m_searchWorkspace->groupedTreeModel();
}

DetailPanelWidget* MainWindow::detailPanel() const noexcept {
    return m_searchWorkspace->detailPanel();
}

DisclaimerBanner* MainWindow::disclaimerBanner() const noexcept {
    return m_searchWorkspace->disclaimerBanner();
}

FavoritesWidget* MainWindow::favoritesWidget() const noexcept {
    return m_favoritesWidget;
}

HistoryWidget* MainWindow::historyWidget() const noexcept {
    return m_historyWidget;
}

void MainWindow::setGroupedViewEnabled(bool enabled) {
    m_searchWorkspace->setGroupedViewEnabled(enabled);
}

bool MainWindow::isGroupedViewEnabled() const noexcept {
    return m_searchWorkspace->isGroupedViewEnabled();
}

void MainWindow::navigateToSearch() {
    if (!m_searchPageKey.isEmpty()) {
        navigation(m_searchPageKey);
    }
}

void MainWindow::navigateToFavorites() {
    if (!m_favoritesPageKey.isEmpty()) {
        navigation(m_favoritesPageKey);
    }
}

void MainWindow::navigateToHistory() {
    if (!m_historyPageKey.isEmpty()) {
        navigation(m_historyPageKey);
    }
}

bool MainWindow::switchLanguage(const QString& langCode) {
    const QString normalized = langCode.trimmed().isEmpty() ? QStringLiteral("zh_CN") : langCode.trimmed();
    if (m_translatorInstalled) {
        QCoreApplication::removeTranslator(&m_translator);
        m_translatorInstalled = false;
    }

    const QString qmPath = QStringLiteral(":/i18n/btsearcher_%1.qm").arg(normalized);
    const bool loaded = m_translator.load(qmPath);
    if (loaded) {
        QCoreApplication::installTranslator(&m_translator);
        m_translatorInstalled = true;
    }
    m_currentLanguage = normalized;
    retranslateUi();
    return loaded;
}

void MainWindow::applyTheme(const QString& themeName) {
    const QString normalized = themeName.trimmed().isEmpty() ? QStringLiteral("system") : themeName.trimmed().toLower();
    m_currentTheme = normalized;
    m_applyingTheme = true;
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()); app != nullptr) {
        ThemeManager::applyTheme(*app, normalized);
    }
    m_applyingTheme = false;
}

void MainWindow::retranslateUi() {
    setAccessibleName(tr("BTSearcher Main Window"));
    AccessibilityHelper::configureAppBarButtons(this);

    if (!m_searchPageKey.isEmpty()) {
        setNavigationNodeTitle(m_searchPageKey, tr("Search"));
    }
    if (!m_favoritesPageKey.isEmpty()) {
        setNavigationNodeTitle(m_favoritesPageKey, tr("Favorites"));
    }
    if (!m_historyPageKey.isEmpty()) {
        setNavigationNodeTitle(m_historyPageKey, tr("History"));
    }
    if (!m_settingsFooterKey.isEmpty()) {
        setNavigationNodeTitle(m_settingsFooterKey, tr("Settings"));
    }
    if (!m_shortcutsFooterKey.isEmpty()) {
        setNavigationNodeTitle(m_shortcutsFooterKey, tr("Shortcuts"));
    }
    if (!m_aboutFooterKey.isEmpty()) {
        setNavigationNodeTitle(m_aboutFooterKey, tr("About"));
    }

    m_searchWorkspace->retranslateUi();
    m_favoritesWidget->retranslateUi();
    m_historyWidget->retranslateUi();
}

void MainWindow::openSettingsDialog(int initialTabIndex) {
    SettingsDialog dialog(m_context.settingsService(), m_context.httpClient(), &m_context.providerRegistry(), this);
    if (initialTabIndex >= 0) {
        dialog.setInitialTabIndex(initialTabIndex);
    }

    connect(&dialog, &SettingsDialog::settingsApplied, this, [this](const AppSettings& updated) {
        m_context.applySettings(updated);
        m_searchWorkspace->setSites(m_context.allConfiguredSites());
        if (updated.language != m_currentLanguage) {
            switchLanguage(updated.language);
        }
        if (updated.theme.toLower() != m_currentTheme) {
            applyTheme(updated.theme);
        }
        notifyStatus(tr("Settings saved"));
    });
    connect(&dialog, &SettingsDialog::clearMetadataCacheRequested, this, [this]() {
        if (!m_context.metadataResolver().clearCache()) {
            notifyStatus(tr("Failed to clear metadata cache"), true);
        } else {
            notifyStatus(tr("Metadata cache cleared"));
        }
    });
    connect(&dialog, &SettingsDialog::resetDisclaimerRequested, this, [this]() {
        if (auto res = m_context.disclaimerService().resetAcceptance(); !res.has_value()) {
            notifyStatus(res.error(), true);
        }
    });
    connect(&dialog, &SettingsDialog::clearHistoryRequested, this, [this]() {
        if (auto res = m_context.libraryRepository().clearHistory(); res.has_value()) {
            m_historyWidget->refresh();
        }
    });

    QPointer<QWidget> previousFocus(QApplication::focusWidget());
    dialog.exec();
    if (previousFocus != nullptr && previousFocus->isVisible() && previousFocus->isEnabled()) {
        previousFocus->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::showShortcutsDialog() {
    QPointer<QWidget> previousFocus(QApplication::focusWidget());
    ShortcutsDialog dialog(this);
    dialog.exec();
    if (previousFocus != nullptr && previousFocus->isVisible() && previousFocus->isEnabled()) {
        previousFocus->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::showAboutDialog() {
    QPointer<QWidget> previousFocus(QApplication::focusWidget());
    AboutDialog dialog(this);
    dialog.exec();
    if (previousFocus != nullptr && previousFocus->isVisible() && previousFocus->isEnabled()) {
        previousFocus->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::saveUiState() {
    const SearchWorkspaceState ws = m_searchWorkspace->captureState();
    UiStateSnapshot snap;
    snap.windowGeometry = saveGeometry();
    snap.splitterState = ws.splitterState;
    snap.tableColumnWidths = ws.tableColumnWidths;
    snap.filterBarVisible = ws.filterBarVisible;
    snap.filterBarExpanded = ws.filterBarExpanded;
    snap.detailPanelVisible = ws.detailPanelVisible;
    snap.groupedViewEnabled = ws.groupedViewEnabled;
    m_uiStateStore.save(snap);
}

void MainWindow::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ElaWindow::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveUiState();
    ElaWindow::closeEvent(event);
}

void MainWindow::setupNavigation() {
    m_searchWorkspace = new SearchWorkspaceWidget(m_context.httpClient(), this);
    m_favoritesWidget = new FavoritesWidget(m_context.libraryRepository(), this);
    m_historyWidget = new HistoryWidget(m_context.libraryRepository(), this);

    addPageNode(tr("Search"), m_searchWorkspace, ElaIconType::MagnifyingGlass);
    m_searchPageKey = m_searchWorkspace->property("ElaPageKey").toString();

    addPageNode(tr("Favorites"), m_favoritesWidget, ElaIconType::Star);
    m_favoritesPageKey = m_favoritesWidget->property("ElaPageKey").toString();

    addPageNode(tr("History"), m_historyWidget, ElaIconType::ClockRotateLeft);
    m_historyPageKey = m_historyWidget->property("ElaPageKey").toString();

    addFooterNode(tr("Settings"), m_settingsFooterKey, 0, ElaIconType::Gear);
    addFooterNode(tr("Shortcuts"), m_shortcutsFooterKey, 0, ElaIconType::Keyboard);
    addFooterNode(tr("About"), m_aboutFooterKey, 0, ElaIconType::CircleInfo);

    connect(this, &ElaWindow::navigationNodeClicked, this,
            [this](ElaNavigationType::NavigationNodeType nodeType, const QString& nodeKey) {
                if (nodeType != ElaNavigationType::FooterNode) {
                    return;
                }
                if (nodeKey == m_settingsFooterKey) {
                    openSettingsDialog();
                } else if (nodeKey == m_shortcutsFooterKey) {
                    showShortcutsDialog();
                } else if (nodeKey == m_aboutFooterKey) {
                    showAboutDialog();
                }
            });
}

void MainWindow::setupConnections() {
    SearchOrchestrator& orchestrator = m_context.searchOrchestrator();

    connect(m_searchWorkspace, &SearchWorkspaceWidget::searchRequested, this, &MainWindow::startSearch);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::cancelRequested, &orchestrator,
            &SearchOrchestrator::cancelSearch);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::copyMagnetRequested, m_actionController,
            &TorrentActionController::copyMagnet);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::copyMagnetsBatchRequested, m_actionController,
            &TorrentActionController::copyMagnetsBatch);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::openClientRequested, m_actionController,
            &TorrentActionController::openInClient);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::downloadTorrentRequested, m_actionController,
            &TorrentActionController::downloadTorrent);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::openDetailUrlRequested, m_actionController,
            &TorrentActionController::openDetailUrl);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::toggleFavoriteRequested, m_actionController,
            &TorrentActionController::toggleFavorite);
    connect(m_searchWorkspace, &SearchWorkspaceWidget::siteStatusRequested, this, &MainWindow::showSiteStatusDialog);

    connect(m_favoritesWidget, &FavoritesWidget::copyMagnetRequested, m_actionController,
            &TorrentActionController::copyMagnet);
    connect(m_favoritesWidget, &FavoritesWidget::openClientRequested, m_actionController,
            &TorrentActionController::openInClient);
    connect(m_favoritesWidget, &FavoritesWidget::downloadTorrentRequested, m_actionController,
            &TorrentActionController::downloadTorrent);
    connect(m_favoritesWidget, &FavoritesWidget::openDetailUrlRequested, m_actionController,
            &TorrentActionController::openDetailUrl);
    connect(m_favoritesWidget, &FavoritesWidget::favoriteRemoved, this,
            [this](const QString& id) { m_searchWorkspace->setFavorite(id, false); });

    connect(m_historyWidget, &HistoryWidget::searchRequested, this, [this](const QString& query, Category category) {
        navigateToSearch();
        startSearch(query, category, m_searchWorkspace->searchBar()->selectedProviderIds());
    });

    connect(m_actionController, &TorrentActionController::statusMessage, this,
            [this](const QString& msg) { notifyStatus(msg); });
    connect(m_actionController, &TorrentActionController::resultUpdated, m_searchWorkspace,
            &SearchWorkspaceWidget::updateResultItem);
    connect(m_actionController, &TorrentActionController::favoriteChanged, this, [this](const QString& id, bool fav) {
        m_searchWorkspace->setFavorite(id, fav);
        m_favoritesWidget->refresh();
    });

    connect(&orchestrator, &SearchOrchestrator::metadataDetected, this,
            [this](const ParsedMetadataId& id) { m_activeMetadataId = id.normalizedId; });
    connect(&orchestrator, &SearchOrchestrator::metadataResolved, this, [this](const MetadataInfo& info) {
        m_activeMetadata = info;
        m_searchWorkspace->updateMetadataContext(info);
    });
    connect(&orchestrator, &SearchOrchestrator::metadataWarning, this,
            [this](const QString& msg) { notifyStatus(msg, true); });
    connect(&orchestrator, &SearchOrchestrator::providerResultsReady, this,
            [this](const QString&, const QList<TorrentResult>& results) {
                m_searchWorkspace->appendProviderResults(results);
                m_searchWorkspace->setStatusSummary(tr("%n result(s)", "", m_searchWorkspace->tableModel()->rowCount()),
                                                    currentErrorCount());
            });
    connect(&orchestrator, &SearchOrchestrator::providerStatusChanged, this,
            [this](const QString& providerId, const QString& status, bool isError) {
                m_providerStatuses.insert(providerId, {status, isError});
                m_searchWorkspace->setStatusSummary(tr("%n result(s)", "", m_searchWorkspace->tableModel()->rowCount()),
                                                    currentErrorCount());
            });
    connect(&orchestrator, &SearchOrchestrator::searchFinished, this, [this](int totalCount) {
        const int errs = currentErrorCount();
        m_searchWorkspace->finishSearchUi(totalCount, errs);
        if (!m_activeQuery.trimmed().isEmpty()) {
            if (const auto res = m_context.libraryRepository().addHistory(m_activeQuery, m_activeCategory,
                                                                          m_activeMetadataId, totalCount);
                res.has_value()) {
                m_historyWidget->refresh();
            }
        }
        const QString countSummary = tr("%n result(s)", "", totalCount);
        AccessibilityHelper::announce(
            this, errs > 0 ? tr("Search finished: %1, %2").arg(countSummary, tr("%n site error(s)", "", errs))
                           : tr("Search finished: %1").arg(countSummary));
    });
}

void MainWindow::setupShortcuts() {
    auto bind = [this](const QKeySequence& seq, auto&& fn) {
        auto* sc = new QShortcut(seq, this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, std::forward<decltype(fn)>(fn));
    };

    bind(QKeySequence(QStringLiteral("Ctrl+F")), [this]() {
        const QString pageKey = getCurrentNavigationPageKey();
        if (pageKey == m_favoritesPageKey) {
            m_favoritesWidget->focusFilterInput();
            return;
        }
        if (pageKey == m_historyPageKey) {
            m_historyWidget->focusFilterInput();
            return;
        }
        navigateToSearch();
        m_searchWorkspace->focusSearchInput();
    });
    bind(QKeySequence(QStringLiteral("Ctrl+L")), [this]() {
        navigateToSearch();
        m_searchWorkspace->focusSearchInput();
    });
    bind(QKeySequence(QStringLiteral("Ctrl+Shift+F")), [this]() {
        navigateToSearch();
        m_searchWorkspace->focusFilterInput();
    });
    bind(QKeySequence(Qt::Key_F6), [this]() {
        if (getCurrentNavigationPageKey() == m_searchPageKey) {
            m_searchWorkspace->cycleFocusRegion(true);
        }
    });
    bind(QKeySequence(QStringLiteral("Shift+F6")), [this]() {
        if (getCurrentNavigationPageKey() == m_searchPageKey) {
            m_searchWorkspace->cycleFocusRegion(false);
        }
    });
    bind(QKeySequence(Qt::Key_F5), [this]() {
        const QString q = m_searchWorkspace->searchBar()->queryText();
        if (!q.isEmpty()) {
            startSearch(q, m_searchWorkspace->searchBar()->selectedCategory(),
                        m_searchWorkspace->searchBar()->selectedProviderIds());
        }
    });
    bind(QKeySequence(Qt::Key_Escape), [this]() {
        if (QApplication::activePopupWidget() != nullptr || QApplication::activeModalWidget() != nullptr ||
            m_searchWorkspace->searchBar()->isSitesPopupVisible()) {
            return;
        }
        if (m_context.searchOrchestrator().isSearching()) {
            m_context.searchOrchestrator().cancelSearch();
        }
    });
    bind(QKeySequence(QStringLiteral("Ctrl+1")), [this]() { navigateToSearch(); });
    bind(QKeySequence(QStringLiteral("Ctrl+2")), [this]() { navigateToFavorites(); });
    bind(QKeySequence(QStringLiteral("Ctrl+3")), [this]() { navigateToHistory(); });
    bind(QKeySequence(QStringLiteral("Ctrl+G")), [this]() {
        navigateToSearch();
        m_searchWorkspace->setGroupedViewEnabled(!m_searchWorkspace->isGroupedViewEnabled());
    });
    bind(QKeySequence(QStringLiteral("Ctrl+Shift+D")), [this]() {
        navigateToSearch();
        m_searchWorkspace->setDetailPanelVisible(!m_searchWorkspace->isDetailPanelVisible());
    });
    bind(QKeySequence(QStringLiteral("Ctrl+O")), [this]() {
        if (getCurrentNavigationPageKey() == m_searchPageKey) {
            m_searchWorkspace->activateCurrentResult();
        }
    });
    bind(QKeySequence(QStringLiteral("Ctrl+D")), [this]() {
        if (getCurrentNavigationPageKey() == m_searchPageKey) {
            if (const auto item = m_searchWorkspace->selectedResult(); item.has_value()) {
                m_actionController->toggleFavorite(*item);
            }
        }
    });
    bind(QKeySequence(QStringLiteral("Ctrl+,")), [this]() { openSettingsDialog(); });
    bind(QKeySequence(Qt::Key_F1), [this]() { showShortcutsDialog(); });
    bind(QKeySequence(QStringLiteral("Shift+F1")), [this]() { showAboutDialog(); });
    bind(QKeySequence(QStringLiteral("Ctrl+Q")), [this]() { close(); });
}

void MainWindow::restoreUiState() {
    const UiStateSnapshot snap = m_uiStateStore.load();
    if (!snap.windowGeometry.isEmpty()) {
        restoreGeometry(snap.windowGeometry);
    }
    SearchWorkspaceState ws;
    ws.splitterState = snap.splitterState;
    ws.tableColumnWidths = snap.tableColumnWidths;
    ws.filterBarVisible = snap.filterBarVisible;
    ws.filterBarExpanded = snap.filterBarExpanded;
    ws.detailPanelVisible = snap.detailPanelVisible;
    ws.groupedViewEnabled = snap.groupedViewEnabled;
    m_searchWorkspace->restoreState(ws);
}

void MainWindow::startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds) {
    const QString trimmed = rawQuery.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    m_activeQuery = trimmed;
    m_activeCategory = category;
    m_activeMetadataId.clear();
    m_activeMetadata.reset();
    m_providerStatuses.clear();

    m_searchWorkspace->beginSearchUi(trimmed, category);
    AccessibilityHelper::announce(this, tr("Searching for %1").arg(trimmed));
    m_context.searchOrchestrator().startSearch(trimmed, category, selectedProviderIds, m_context.settings());
}

void MainWindow::showSiteStatusDialog() {
    QPointer<QWidget> previousFocus(QApplication::focusWidget());
    QList<SiteStatusRow> rows;
    rows.reserve(m_providerStatuses.size());
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        rows.append({it.key(), providerDisplayName(it.key()), it.value().status, it.value().isError});
    }
    SiteStatusDialog dialog(rows, true, this);
    connect(&dialog, &SiteStatusDialog::openSettingsRequested, this, [this]() { openSettingsDialog(0); });
    dialog.exec();
    if (previousFocus != nullptr && previousFocus->isVisible() && previousFocus->isEnabled()) {
        previousFocus->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::notifyStatus(const QString& message, bool isError) {
    if (message.trimmed().isEmpty()) {
        return;
    }
    AccessibilityHelper::announce(this, message);
    if (!isVisible()) {
        return;
    }
    if (isError) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, tr("Notice"), message, 3500, this);
    } else {
        ElaMessageBar::success(ElaMessageBarType::TopRight, tr("Done"), message, 2200, this);
    }
}

QString MainWindow::providerDisplayName(const QString& providerId) const {
    if (const auto provider = m_context.providerRegistry().findById(providerId); provider != nullptr) {
        return localizedSiteDisplayName(providerId, provider->displayName());
    }
    return localizedSiteDisplayName(providerId);
}

int MainWindow::currentErrorCount() const {
    int count = 0;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (it.value().isError) {
            ++count;
        }
    }
    return count;
}

} // namespace btsearcher

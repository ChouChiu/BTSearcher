// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/MainWindow.h"

#include "app/AboutDialog.h"
#include "app/ThemeManager.h"
#include "features/disclaimer/DisclaimerDialog.h"
#include "features/metadata/MetadataIdParser.h"
#include "features/settings/SettingsDialog.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace btsearcher {
namespace {

QString sanitizeFileName(const QString& title) {
    QString clean = title.trimmed();
    static const QRegularExpression kBadChars(QStringLiteral(R"([\\/:*?"<>|\r\n\t]+)"));
    clean.replace(kBadChars, QStringLiteral("_"));
    if (clean.size() > 120) {
        clean.truncate(120);
    }
    if (clean.isEmpty()) {
        clean = QStringLiteral("download");
    }
    if (!clean.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)) {
        clean += QStringLiteral(".torrent");
    }
    return clean;
}

QString resolveMagnetUri(const TorrentResult& item) {
    if (!item.magnetUri.trimmed().isEmpty()) {
        return item.magnetUri.trimmed();
    }
    if (!item.infoHash.trimmed().isEmpty()) {
        return buildMagnetUri(item.infoHash, item.title);
    }
    return {};
}

bool isAuthRelatedError(const QString& text) {
    const QString lower = text.toLower();
    return lower.contains(QLatin1String("auth")) || lower.contains(QLatin1String("login")) ||
           lower.contains(QLatin1String("log in")) || lower.contains(QLatin1String("cookie")) ||
           lower.contains(QLatin1String("session")) || lower.contains(QLatin1String("401")) ||
           lower.contains(QLatin1String("anti-bot")) || lower.contains(QLatin1String("cloudflare")) ||
           lower.contains(QLatin1String("ddos-guard")) || lower.contains(QLatin1String("blocked")) ||
           lower.contains(QStringLiteral("\u767b\u5f55")) || lower.contains(QStringLiteral("\u8ba4\u8bc1")) ||
           lower.contains(QStringLiteral("\u53cd\u722c\u866b")) || lower.contains(QStringLiteral("\u62e6\u622a"));
}

QColor blendColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha));
}

QString truncateSingleLine(const QString& text, qsizetype maxLen = 110) {
    QString single = text;
    single.replace(QLatin1Char('\r'), QLatin1Char(' '));
    single.replace(QLatin1Char('\n'), QLatin1Char(' '));
    single = single.simplified();
    if (single.size() > maxLen) {
        single = single.left(maxLen - 1) + QStringLiteral("\u2026");
    }
    return single;
}

} // namespace

MainWindow::MainWindow(AppContext& context, QWidget* parent) : QMainWindow(parent), m_context(context) {
    ThemeManager::ensureResourcesInitialized();

    setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));
    resize(1280, 800);
    setMinimumSize(900, 600);

    setupMenus();
    setupCentralUi();
    setupConnections();
    setupShortcuts();

    const AppSettings initialSettings = m_context.settings();
    const QList<SiteConfig> sites = m_context.allConfiguredSites();
    m_searchBar->setSites(sites);
    m_filterSortBar->setSites(sites);
    const QSet<QString> initialFavs = m_context.libraryRepository().favoriteIds();
    m_tableModel->setFavoriteIds(initialFavs);
    m_groupedModel->setFavoriteIds(initialFavs);

    m_currentTheme = initialSettings.theme;
    m_currentLanguage = initialSettings.language;
    updateThemeMenuSelection(m_currentTheme);
    updateLanguageMenuSelection(m_currentLanguage);

    applyTheme(m_currentTheme);
    switchLanguage(m_currentLanguage);
    updateStatusSummary();
}

MainWindow::~MainWindow() {
    if (m_translatorInstalled) {
        QCoreApplication::removeTranslator(&m_translator);
        m_translatorInstalled = false;
    }
}

SearchBarWidget* MainWindow::searchBar() const noexcept {
    return m_searchBar;
}

FilterSortBarWidget* MainWindow::filterSortBar() const noexcept {
    return m_filterSortBar;
}

QTableView* MainWindow::resultsTableView() const noexcept {
    return m_resultsTableView;
}

QTreeView* MainWindow::groupedTreeView() const noexcept {
    return m_groupedTreeView;
}

TorrentTableModel* MainWindow::tableModel() const noexcept {
    return m_tableModel;
}

TorrentProxyModel* MainWindow::proxyModel() const noexcept {
    return m_proxyModel;
}

SubtitleGroupTreeModel* MainWindow::groupedTreeModel() const noexcept {
    return m_groupedModel;
}

DetailPanelWidget* MainWindow::detailPanel() const noexcept {
    return m_detailPanel;
}

DisclaimerBanner* MainWindow::disclaimerBanner() const noexcept {
    return m_disclaimerBanner;
}

QTabWidget* MainWindow::tabWidget() const noexcept {
    return m_tabWidget;
}

FavoritesWidget* MainWindow::favoritesWidget() const noexcept {
    return m_favoritesWidget;
}

HistoryWidget* MainWindow::historyWidget() const noexcept {
    return m_historyWidget;
}

void MainWindow::setGroupedViewEnabled(bool enabled) {
    if (m_resultsViewStack == nullptr) {
        return;
    }

    m_listViewButton->setChecked(!enabled);
    m_groupedViewButton->setChecked(enabled);
    m_resultsViewStack->setCurrentIndex(enabled ? 1 : 0);

    m_episodeOrderButton->setVisible(enabled);
    m_expandAllButton->setVisible(enabled);
    m_collapseAllButton->setVisible(enabled);

    if (enabled) {
        m_groupedModel->rebuildNow();
        expandInitialGroupsIfCollapsed();
    }
    syncSelectionToDetailPanel();
}

bool MainWindow::isGroupedViewEnabled() const noexcept {
    return m_resultsViewStack != nullptr && m_resultsViewStack->currentIndex() == 1;
}

void MainWindow::setupMenus() {
    m_fileMenu = menuBar()->addMenu(QString());
    m_focusSearchAction = m_fileMenu->addAction(
        QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))), QString());
    m_focusSearchAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
    m_cancelSearchAction = m_fileMenu->addAction(QIcon::fromTheme(QStringLiteral("process-stop")), QString());
    m_cancelSearchAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_cancelSearchAction->setEnabled(false);
    m_fileMenu->addSeparator();
    m_quitAction = m_fileMenu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), QString());
    m_quitAction->setShortcut(QKeySequence::Quit);

    m_viewMenu = menuBar()->addMenu(QString());
    m_toggleFilterBarAction = m_viewMenu->addAction(QString());
    m_toggleFilterBarAction->setCheckable(true);
    m_toggleFilterBarAction->setChecked(true);

    m_toggleDetailPanelAction = m_viewMenu->addAction(QString());
    m_toggleDetailPanelAction->setCheckable(true);
    m_toggleDetailPanelAction->setChecked(true);

    m_viewMenu->addSeparator();

    m_themeMenu = m_viewMenu->addMenu(QString());
    m_themeActionGroup = new QActionGroup(this);
    m_themeActionGroup->setExclusive(true);

    m_themeSystemAction = m_themeMenu->addAction(QString());
    m_themeSystemAction->setCheckable(true);
    m_themeSystemAction->setData(QStringLiteral("system"));
    m_themeActionGroup->addAction(m_themeSystemAction);

    m_themeLightAction = m_themeMenu->addAction(QString());
    m_themeLightAction->setCheckable(true);
    m_themeLightAction->setData(QStringLiteral("light"));
    m_themeActionGroup->addAction(m_themeLightAction);

    m_themeDarkAction = m_themeMenu->addAction(QString());
    m_themeDarkAction->setCheckable(true);
    m_themeDarkAction->setData(QStringLiteral("dark"));
    m_themeActionGroup->addAction(m_themeDarkAction);

    m_languageMenu = m_viewMenu->addMenu(QString());
    m_languageActionGroup = new QActionGroup(this);
    m_languageActionGroup->setExclusive(true);

    m_langZhAction = m_languageMenu->addAction(QStringLiteral("\u7B80\u4F53\u4E2D\u6587 (zh_CN)"));
    m_langZhAction->setCheckable(true);
    m_langZhAction->setData(QStringLiteral("zh_CN"));
    m_languageActionGroup->addAction(m_langZhAction);

    m_langEnAction = m_languageMenu->addAction(QStringLiteral("English (en_US)"));
    m_langEnAction->setCheckable(true);
    m_langEnAction->setData(QStringLiteral("en_US"));
    m_languageActionGroup->addAction(m_langEnAction);

    m_toolsMenu = menuBar()->addMenu(QString());
    m_settingsAction = m_toolsMenu->addAction(
        QIcon::fromTheme(QStringLiteral("configure"), QIcon(QStringLiteral(":/icons/settings.svg"))), QString());
    m_settingsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    m_toolsMenu->addSeparator();
    m_clearCacheAction = m_toolsMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-clear")), QString());

    m_helpMenu = menuBar()->addMenu(QString());
    m_disclaimerAction = m_helpMenu->addAction(
        QIcon::fromTheme(QStringLiteral("dialog-warning"), QIcon(QStringLiteral(":/icons/warning.svg"))), QString());
    m_aboutAction = m_helpMenu->addAction(
        QIcon::fromTheme(QStringLiteral("help-about"), QIcon(QStringLiteral(":/icons/app.svg"))), QString());
}

void MainWindow::setupCentralUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);

    m_searchBar = new SearchBarWidget(central);
    rootLayout->addWidget(m_searchBar);

    m_filterSortBar = new FilterSortBarWidget(central);
    rootLayout->addWidget(m_filterSortBar);

    m_tabWidget = new QTabWidget(central);

    // Tab 0: Search Results
    auto* resultsTab = new QWidget(m_tabWidget);
    auto* resultsLayout = new QVBoxLayout(resultsTab);
    resultsLayout->setContentsMargins(4, 4, 4, 4);
    resultsLayout->setSpacing(6);

    // Inline native error/warning banner (hidden by default)
    m_errorBanner = new QFrame(resultsTab);
    m_errorBanner->setFrameShape(QFrame::StyledPanel);
    m_errorBanner->setFrameShadow(QFrame::Plain);
    m_errorBanner->setAutoFillBackground(true);
    m_errorBanner->setVisible(false);

    auto* errorBannerLayout = new QHBoxLayout(m_errorBanner);
    errorBannerLayout->setContentsMargins(8, 6, 8, 6);
    errorBannerLayout->setSpacing(8);

    m_errorBannerIcon = new QLabel(m_errorBanner);
    m_errorBannerIcon->setPixmap(
        QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning))
            .pixmap(18, 18));
    m_errorBannerIcon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorBannerIcon, 0, Qt::AlignTop);

    m_errorBannerLabel = new QLabel(m_errorBanner);
    m_errorBannerLabel->setWordWrap(true);
    m_errorBannerLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_errorBannerLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    errorBannerLayout->addWidget(m_errorBannerLabel, 1);

    m_errorAuthButton = new QPushButton(m_errorBanner);
    m_errorAuthButton->setIcon(
        QIcon::fromTheme(QStringLiteral("dialog-password"), QIcon(QStringLiteral(":/icons/settings.svg"))));
    m_errorAuthButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_errorAuthButton->setVisible(false);
    errorBannerLayout->addWidget(m_errorAuthButton, 0, Qt::AlignVCenter);

    m_errorDetailsButton = new QPushButton(m_errorBanner);
    m_errorDetailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorDetailsButton, 0, Qt::AlignVCenter);

    m_errorCloseButton = new QToolButton(m_errorBanner);
    m_errorCloseButton->setAutoRaise(true);
    m_errorCloseButton->setIcon(
        QIcon::fromTheme(QStringLiteral("window-close"), style()->standardIcon(QStyle::SP_TitleBarCloseButton)));
    m_errorCloseButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorCloseButton, 0, Qt::AlignTop);

    resultsLayout->addWidget(m_errorBanner);

    // Compact native view-mode bar (List vs By Group)
    auto* viewBarLayout = new QHBoxLayout();
    viewBarLayout->setContentsMargins(0, 0, 0, 0);
    viewBarLayout->setSpacing(4);

    m_viewModeButtonGroup = new QButtonGroup(this);
    m_viewModeButtonGroup->setExclusive(true);

    m_listViewButton = new QToolButton(resultsTab);
    m_listViewButton->setCheckable(true);
    m_listViewButton->setChecked(true);
    m_listViewButton->setAutoRaise(true);
    m_listViewButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_listViewButton->setIcon(QIcon::fromTheme(QStringLiteral("view-list-details"),
                                               style()->standardIcon(QStyle::SP_FileDialogDetailedView)));
    m_viewModeButtonGroup->addButton(m_listViewButton, 0);
    viewBarLayout->addWidget(m_listViewButton);

    m_groupedViewButton = new QToolButton(resultsTab);
    m_groupedViewButton->setCheckable(true);
    m_groupedViewButton->setAutoRaise(true);
    m_groupedViewButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_groupedViewButton->setIcon(
        QIcon::fromTheme(QStringLiteral("view-list-tree"), style()->standardIcon(QStyle::SP_DirIcon)));
    m_viewModeButtonGroup->addButton(m_groupedViewButton, 1);
    viewBarLayout->addWidget(m_groupedViewButton);

    viewBarLayout->addSpacing(8);

    m_episodeOrderButton = new QToolButton(resultsTab);
    m_episodeOrderButton->setAutoRaise(true);
    m_episodeOrderButton->setVisible(false);
    viewBarLayout->addWidget(m_episodeOrderButton);

    m_expandAllButton = new QToolButton(resultsTab);
    m_expandAllButton->setAutoRaise(true);
    m_expandAllButton->setVisible(false);
    viewBarLayout->addWidget(m_expandAllButton);

    m_collapseAllButton = new QToolButton(resultsTab);
    m_collapseAllButton->setAutoRaise(true);
    m_collapseAllButton->setVisible(false);
    viewBarLayout->addWidget(m_collapseAllButton);

    viewBarLayout->addStretch(1);
    resultsLayout->addLayout(viewBarLayout);

    m_resultsSplitter = new QSplitter(Qt::Horizontal, resultsTab);
    m_resultsSplitter->setChildrenCollapsible(false);

    m_tableModel = new TorrentTableModel(this);
    m_proxyModel = new TorrentProxyModel(this);
    m_proxyModel->setSourceModel(m_tableModel);
    m_proxyModel->setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    m_proxyModel->setSecondarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);

    m_groupedModel = new SubtitleGroupTreeModel(this);
    m_groupedModel->setSourceProxyModel(m_proxyModel);

    m_resultsViewStack = new QStackedWidget(m_resultsSplitter);

    m_resultsTableView = new QTableView(m_resultsViewStack);
    m_resultsTableView->setModel(m_proxyModel);
    m_resultsTableView->setFrameShape(QFrame::StyledPanel);
    m_resultsTableView->setShowGrid(false);
    m_resultsTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_resultsTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_resultsTableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_resultsTableView->setAlternatingRowColors(true);
    m_resultsTableView->setSortingEnabled(true);
    m_resultsTableView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_resultsTableView->setWordWrap(false);
    m_resultsTableView->verticalHeader()->setVisible(false);
    m_resultsTableView->verticalHeader()->setDefaultSectionSize(m_resultsTableView->fontMetrics().height() + 8);
    m_resultsTableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_resultsTableView->horizontalHeader()->setStretchLastSection(false);
    m_resultsTableView->horizontalHeader()->setSortIndicator(TorrentTableModel::ColSeeders, Qt::DescendingOrder);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColTitle, 240);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSite, 86);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColVersion, 76);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSize, 74);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSeeders, 74);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColUploadTime, 112);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColRating, 58);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColVideoQuality, 98);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColAudioQuality, 96);

    m_groupedTreeView = new QTreeView(m_resultsViewStack);
    m_groupedTreeView->setModel(m_groupedModel);
    m_groupedTreeView->setFrameShape(QFrame::StyledPanel);
    m_groupedTreeView->setAlternatingRowColors(true);
    m_groupedTreeView->setUniformRowHeights(true);
    m_groupedTreeView->setAnimated(true);
    m_groupedTreeView->setRootIsDecorated(true);
    m_groupedTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_groupedTreeView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_groupedTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_groupedTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_groupedTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_groupedTreeView->header()->setStretchLastSection(false);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColGroupOrTitle, 320);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColEpisode, 84);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSite, 108);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSize, 78);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSeeders, 78);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColVideoQuality, 105);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColAudioQuality, 100);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColUploadTime, 118);

    m_resultsViewStack->addWidget(m_resultsTableView);
    m_resultsViewStack->addWidget(m_groupedTreeView);

    m_detailPanel = new DetailPanelWidget(m_context.httpClient(), m_resultsSplitter);

    m_resultsSplitter->addWidget(m_resultsViewStack);
    m_resultsSplitter->addWidget(m_detailPanel);
    m_resultsSplitter->setStretchFactor(0, 3);
    m_resultsSplitter->setStretchFactor(1, 1);
    m_resultsSplitter->setSizes({880, 380});

    resultsLayout->addWidget(m_resultsSplitter, 1);
    m_tabWidget->addTab(resultsTab, QString());

    // Tab 1: Favorites
    m_favoritesWidget = new FavoritesWidget(m_context.libraryRepository(), m_tabWidget);
    m_tabWidget->addTab(m_favoritesWidget, QString());

    // Tab 2: Search History
    m_historyWidget = new HistoryWidget(m_context.libraryRepository(), m_tabWidget);
    m_tabWidget->addTab(m_historyWidget, QString());

    rootLayout->addWidget(m_tabWidget, 1);

    // Persistent bottom Disclaimer Banner
    m_disclaimerBanner = new DisclaimerBanner(central);
    rootLayout->addWidget(m_disclaimerBanner);

    setCentralWidget(central);

    // Status bar
    m_statusMessageLabel = new QLabel(this);
    m_statusCountLabel = new QLabel(this);
    m_statusErrorButton = new QToolButton(this);
    m_statusErrorButton->setAutoRaise(true);
    m_statusErrorButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_statusErrorButton->setIcon(
        QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    m_statusErrorButton->setVisible(false);

    statusBar()->addWidget(m_statusMessageLabel, 1);
    statusBar()->addPermanentWidget(m_statusCountLabel);
    statusBar()->addPermanentWidget(m_statusErrorButton);

    updateErrorBannerPalette();
}

void MainWindow::setupConnections() {
    // Menus
    connect(m_focusSearchAction, &QAction::triggered, m_searchBar, &SearchBarWidget::focusSearchInput);
    connect(m_cancelSearchAction, &QAction::triggered, &m_context.searchOrchestrator(),
            &SearchOrchestrator::cancelSearch);
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    connect(m_toggleFilterBarAction, &QAction::toggled, m_filterSortBar, &QWidget::setVisible);
    connect(m_toggleDetailPanelAction, &QAction::toggled, m_detailPanel, &QWidget::setVisible);

    connect(m_themeActionGroup, &QActionGroup::triggered, this, [this](QAction* action) {
        if (action == nullptr) {
            return;
        }
        const QString theme = action->data().toString();
        applyTheme(theme);
        AppSettings updated = m_context.settings();
        if (updated.theme != theme) {
            updated.theme = theme;
            m_context.applySettings(updated);
        }
    });

    connect(m_languageActionGroup, &QActionGroup::triggered, this, [this](QAction* action) {
        if (action == nullptr) {
            return;
        }
        const QString lang = action->data().toString();
        switchLanguage(lang);
        AppSettings updated = m_context.settings();
        if (updated.language != lang) {
            updated.language = lang;
            m_context.applySettings(updated);
        }
    });

    connect(m_settingsAction, &QAction::triggered, this, [this]() { openSettingsDialog(-1); });
    connect(m_clearCacheAction, &QAction::triggered, this, [this]() {
        m_context.metadataResolver().clearCache();
        m_statusMessageLabel->setText(tr("Metadata cache cleared."));
    });

    connect(m_disclaimerAction, &QAction::triggered, this, [this]() { DisclaimerDialog::showDetails(this); });
    connect(m_aboutAction, &QAction::triggered, this, [this]() {
        AboutDialog dialog(this);
        dialog.exec();
    });

    // Search bar & Filter/Sort bar
    connect(m_searchBar, &SearchBarWidget::searchTriggered, this, &MainWindow::startSearch);
    connect(m_searchBar, &SearchBarWidget::cancelTriggered, &m_context.searchOrchestrator(),
            &SearchOrchestrator::cancelSearch);

    connect(m_filterSortBar, &FilterSortBarWidget::sortChanged, this,
            [this](TorrentProxyModel::SortField primary, Qt::SortOrder primaryOrder,
                   TorrentProxyModel::SortField secondary, Qt::SortOrder secondaryOrder) {
                m_proxyModel->setSecondarySort(secondary, secondaryOrder);
                m_proxyModel->setPrimarySort(primary, primaryOrder);
                const int col = TorrentProxyModel::sortFieldToColumn(primary);
                if (col >= 0) {
                    m_resultsTableView->horizontalHeader()->setSortIndicator(col, primaryOrder);
                }
            });

    connect(m_filterSortBar, &FilterSortBarWidget::filterChanged, this,
            [this](const TorrentProxyModel::FilterCriteria& criteria) {
                m_proxyModel->setFilterCriteria(criteria);
                updateStatusSummary();
            });

    connect(m_proxyModel, &TorrentProxyModel::primarySortChanged, m_filterSortBar,
            &FilterSortBarWidget::syncPrimarySort);

    // View mode toolbar (List vs By Group)
    connect(m_listViewButton, &QToolButton::clicked, this, [this]() { setGroupedViewEnabled(false); });
    connect(m_groupedViewButton, &QToolButton::clicked, this, [this]() { setGroupedViewEnabled(true); });
    connect(m_episodeOrderButton, &QToolButton::clicked, this, [this]() {
        const Qt::SortOrder nextOrder =
            (m_groupedModel->episodeSortOrder() == Qt::AscendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder;
        m_groupedModel->setEpisodeSortOrder(nextOrder);
        updateEpisodeOrderButtonText();
        expandInitialGroupsIfCollapsed();
    });
    connect(m_expandAllButton, &QToolButton::clicked, m_groupedTreeView, &QTreeView::expandAll);
    connect(m_collapseAllButton, &QToolButton::clicked, m_groupedTreeView, &QTreeView::collapseAll);

    // Table selection, double-click & context menu
    connect(m_resultsTableView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection&, const QItemSelection&) { syncSelectionToDetailPanel(); });
    connect(m_resultsTableView, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        if (const auto item = selectedSearchResult(); item.has_value()) {
            handleCopyMagnet(*item);
        }
    });
    connect(m_resultsTableView, &QWidget::customContextMenuRequested, this, &MainWindow::showResultsContextMenu);

    // Grouped tree selection, double-click & context menu
    connect(m_groupedTreeView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection&, const QItemSelection&) { syncSelectionToDetailPanel(); });
    connect(m_groupedTreeView, &QTreeView::doubleClicked, this, [this](const QModelIndex& index) {
        if (m_groupedModel->isGroupIndex(index)) {
            return;
        }
        if (const auto item = m_groupedModel->resultForIndex(index); item.has_value()) {
            handleCopyMagnet(*item);
        }
    });
    connect(m_groupedTreeView, &QWidget::customContextMenuRequested, this, &MainWindow::showGroupedContextMenu);
    connect(m_groupedModel, &QAbstractItemModel::modelReset, this, [this]() {
        if (isGroupedViewEnabled()) {
            expandInitialGroupsIfCollapsed();
        }
    });

    // Detail panel actions
    connect(m_detailPanel, &DetailPanelWidget::copyMagnetRequested, this, &MainWindow::handleCopyMagnet);
    connect(m_detailPanel, &DetailPanelWidget::openClientRequested, this, &MainWindow::handleOpenClient);
    connect(m_detailPanel, &DetailPanelWidget::downloadTorrentRequested, this, &MainWindow::handleDownloadTorrent);
    connect(m_detailPanel, &DetailPanelWidget::openDetailUrlRequested, this, &MainWindow::handleOpenDetailUrl);
    connect(m_detailPanel, &DetailPanelWidget::toggleFavoriteRequested, this, &MainWindow::handleToggleFavorite);

    // Favorites actions
    connect(m_favoritesWidget, &FavoritesWidget::copyMagnetRequested, this, &MainWindow::handleCopyMagnet);
    connect(m_favoritesWidget, &FavoritesWidget::openClientRequested, this, &MainWindow::handleOpenClient);
    connect(m_favoritesWidget, &FavoritesWidget::downloadTorrentRequested, this, &MainWindow::handleDownloadTorrent);
    connect(m_favoritesWidget, &FavoritesWidget::openDetailUrlRequested, this, &MainWindow::handleOpenDetailUrl);
    connect(m_favoritesWidget, &FavoritesWidget::favoriteRemoved, this, [this](const QString& id) {
        m_tableModel->setFavorite(id, false);
        m_groupedModel->setFavorite(id, false);
        if (const auto sel = selectedSearchResult(); sel.has_value() && sel->id == id) {
            m_detailPanel->setFavoriteState(false);
        }
    });

    // History actions
    connect(m_historyWidget, &HistoryWidget::searchRequested, this, [this](const QString& rawQuery, Category category) {
        m_tabWidget->setCurrentIndex(0);
        m_searchBar->setQuery(rawQuery, category);
        startSearch(rawQuery, category, m_searchBar->selectedProviderIds());
    });

    // Error banner & status bar error inspection
    connect(m_errorAuthButton, &QPushButton::clicked, this, [this]() { openSettingsDialog(0); });
    connect(m_errorDetailsButton, &QPushButton::clicked, this, &MainWindow::showSiteStatusDialog);
    connect(m_errorCloseButton, &QToolButton::clicked, this, [this]() {
        m_errorBannerDismissed = true;
        m_errorBanner->setVisible(false);
    });
    connect(m_statusErrorButton, &QToolButton::clicked, this, &MainWindow::showSiteStatusDialog);

    // SearchOrchestrator signals
    auto& orchestrator = m_context.searchOrchestrator();
    connect(&orchestrator, &SearchOrchestrator::searchStarted, this, [this](const QString& rawQuery) {
        m_tableModel->clear();
        m_providerStatuses.clear();
        m_errorBannerDismissed = false;
        m_errorBanner->setVisible(false);
        m_activeMetadata.reset();
        m_activeMetadataId.clear();
        m_detailPanel->setMetadataContext(std::nullopt);
        m_detailPanel->setResult(std::nullopt, false);
        m_searchBar->setSearching(true);
        m_cancelSearchAction->setEnabled(true);
        m_statusMessageLabel->setText(tr("Searching for \"%1\"...").arg(rawQuery));
        updateErrorBanner();
        updateStatusSummary();
        if (isGroupedViewEnabled()) {
            m_groupedModel->rebuildNow();
            expandInitialGroupsIfCollapsed();
        }
    });

    connect(&orchestrator, &SearchOrchestrator::metadataDetected, this, [this](const ParsedMetadataId& id) {
        m_activeMetadataId = id.normalizedId;
        m_statusMessageLabel->setText(
            tr("Resolving %1 metadata (%2)...").arg(MetadataIdParser::badgeText(id.type), id.normalizedId));
    });

    connect(&orchestrator, &SearchOrchestrator::metadataResolved, this, [this](const MetadataInfo& info) {
        m_activeMetadata = info;
        m_detailPanel->setMetadataContext(info);
        QString summary = info.title;
        if (info.year > 0) {
            summary += QStringLiteral(" (%1)").arg(info.year);
        }
        if (info.rating >= 0.0) {
            summary += QStringLiteral(" \u2605 %1").arg(QString::number(info.rating, 'f', 1));
        }
        m_statusMessageLabel->setText(tr("Resolved metadata: %1").arg(summary));
    });

    connect(&orchestrator, &SearchOrchestrator::metadataWarning, this,
            [this](const QString& msg) { m_statusMessageLabel->setText(tr("Metadata lookup warning: %1").arg(msg)); });

    connect(&orchestrator, &SearchOrchestrator::providerResultsReady, this,
            [this](const QString&, const QList<TorrentResult>& results) {
                m_tableModel->appendResults(results);
                updateStatusSummary();
            });

    connect(&orchestrator, &SearchOrchestrator::providerStatusChanged, this,
            [this](const QString& providerId, const QString& status, bool isError) {
                m_providerStatuses.insert(providerId, ProviderStatusEntry{status, isError});
                updateErrorBanner();
                updateStatusSummary();
            });

    connect(&orchestrator, &SearchOrchestrator::searchFinished, this, [this](int totalCount) {
        m_searchBar->setSearching(false);
        m_cancelSearchAction->setEnabled(false);

        if (!m_activeQuery.isEmpty()) {
            if (const auto res = m_context.libraryRepository().addHistory(m_activeQuery, m_activeCategory,
                                                                          m_activeMetadataId, totalCount);
                res.has_value()) {
                m_historyWidget->refresh();
            }
        }

        int errorCount = 0;
        QString singleErrorSite;
        QString singleErrorText;
        for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
            if (it->isError) {
                ++errorCount;
                singleErrorSite = providerDisplayName(it.key());
                singleErrorText = truncateSingleLine(it->status);
            }
        }

        if (errorCount == 1) {
            m_statusMessageLabel->setText(tr("Search complete: %1 result(s) \u2014 %2: %3")
                                              .arg(totalCount)
                                              .arg(singleErrorSite, singleErrorText));
        } else if (errorCount > 1) {
            m_statusMessageLabel->setText(
                tr("Search complete: %1 result(s) (%2 site error(s))").arg(totalCount).arg(errorCount));
        } else {
            m_statusMessageLabel->setText(tr("Search complete: %1 result(s)").arg(totalCount));
        }
        updateErrorBanner();
        updateStatusSummary();
        if (isGroupedViewEnabled()) {
            m_groupedModel->rebuildNow();
            expandInitialGroupsIfCollapsed();
        }
    });

    // Context settings applied
    connect(&m_context, &AppContext::settingsApplied, this, [this](const AppSettings& updated) {
        const QList<SiteConfig> sites = m_context.allConfiguredSites();
        m_searchBar->setSites(sites);
        m_filterSortBar->setSites(sites);
        if (updated.theme != m_currentTheme) {
            applyTheme(updated.theme);
        }
        if (updated.language != m_currentLanguage) {
            switchLanguage(updated.language);
        }
    });
}

void MainWindow::setupShortcuts() {
    auto* copyShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_resultsTableView);
    copyShortcut->setContext(Qt::WidgetShortcut);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        if (const auto item = selectedSearchResult(); item.has_value()) {
            handleCopyMagnet(*item);
        }
    });

    auto* treeCopyShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_groupedTreeView);
    treeCopyShortcut->setContext(Qt::WidgetShortcut);
    connect(treeCopyShortcut, &QShortcut::activated, this, [this]() {
        if (const auto item = selectedSearchResult(); item.has_value()) {
            handleCopyMagnet(*item);
        }
    });

    auto* favShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+D")), this);
    connect(favShortcut, &QShortcut::activated, this, [this]() {
        if (m_tabWidget->currentIndex() == 0) {
            if (const auto item = selectedSearchResult(); item.has_value()) {
                handleToggleFavorite(*item);
            }
        }
    });
}

bool MainWindow::switchLanguage(const QString& langCode) {
    ThemeManager::ensureResourcesInitialized();

    const QString target = langCode.trimmed().isEmpty() ? QStringLiteral("en_US") : langCode.trimmed();

    if (m_translatorInstalled) {
        QCoreApplication::removeTranslator(&m_translator);
        m_translatorInstalled = false;
    }

    bool loaded = false;
    const QString qmPath = QStringLiteral(":/i18n/btsearcher_%1.qm").arg(target);
    if (m_translator.load(qmPath)) {
        QCoreApplication::installTranslator(&m_translator);
        m_translatorInstalled = true;
        loaded = true;
    }

    m_currentLanguage = target;
    updateLanguageMenuSelection(target);
    retranslateUi();

    return loaded || target == QLatin1String("en_US");
}

void MainWindow::applyTheme(const QString& themeName) {
    const QString target = themeName.trimmed().isEmpty() ? QStringLiteral("system") : themeName.trimmed();
    m_currentTheme = target;
    updateThemeMenuSelection(target);

    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()); app != nullptr) {
        ThemeManager::applyTheme(*app, target);
    }
    updateErrorBannerPalette();
    if (m_resultsTableView != nullptr && m_resultsTableView->viewport() != nullptr) {
        m_resultsTableView->viewport()->update();
    }
    if (m_groupedTreeView != nullptr && m_groupedTreeView->viewport() != nullptr) {
        m_groupedTreeView->viewport()->update();
    }
}

void MainWindow::retranslateUi() {
    setWindowTitle(tr("BTSearcher"));

    m_fileMenu->setTitle(tr("&File"));
    m_focusSearchAction->setText(tr("&Focus Search Bar"));
    m_cancelSearchAction->setText(tr("&Cancel Search"));
    m_quitAction->setText(tr("&Quit"));

    m_viewMenu->setTitle(tr("&View"));
    m_toggleFilterBarAction->setText(tr("Show &Filter && Sort Bar"));
    m_toggleDetailPanelAction->setText(tr("Show &Detail Panel"));
    m_themeMenu->setTitle(tr("&Theme"));
    m_themeSystemAction->setText(tr("Follow System"));
    m_themeLightAction->setText(tr("Light"));
    m_themeDarkAction->setText(tr("Dark"));
    m_languageMenu->setTitle(tr("&Language"));

    m_toolsMenu->setTitle(tr("&Tools"));
    m_settingsAction->setText(tr("&Settings..."));
    m_clearCacheAction->setText(tr("Clear &Metadata Cache"));

    m_helpMenu->setTitle(tr("&Help"));
    m_disclaimerAction->setText(tr("Legal &Disclaimer..."));
    m_aboutAction->setText(tr("&About BTSearcher..."));

    m_tabWidget->setTabText(0, tr("Search Results"));
    m_tabWidget->setTabText(1, tr("Favorites"));
    m_tabWidget->setTabText(2, tr("Search History"));

    m_errorAuthButton->setText(tr("Open Settings..."));
    m_errorDetailsButton->setText(tr("View Details"));
    m_errorCloseButton->setToolTip(tr("Dismiss"));

    m_listViewButton->setText(tr("List"));
    m_groupedViewButton->setText(tr("By Group"));
    m_expandAllButton->setText(tr("Expand All"));
    m_collapseAllButton->setText(tr("Collapse All"));
    updateEpisodeOrderButtonText();

    m_searchBar->retranslateUi();
    m_filterSortBar->retranslateUi();
    m_tableModel->retranslateHeaders();
    m_groupedModel->retranslateHeaders();
    m_detailPanel->retranslateUi();
    m_favoritesWidget->retranslateUi();
    m_historyWidget->retranslateUi();
    m_disclaimerBanner->retranslateUi();

    if (m_statusMessageLabel->text().isEmpty()) {
        m_statusMessageLabel->setText(tr("Ready"));
    }
    updateErrorBanner();
    updateStatusSummary();
}

void MainWindow::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateErrorBannerPalette();
            break;
        default:
            break;
        }
    }
    QMainWindow::changeEvent(event);
}

std::optional<TorrentResult> MainWindow::selectedSearchResult() const {
    if (isGroupedViewEnabled()) {
        const QModelIndex treeIndex = m_groupedTreeView->currentIndex();
        if (!treeIndex.isValid()) {
            return std::nullopt;
        }
        return m_groupedModel->resultForIndex(treeIndex);
    }

    const QModelIndex proxyIndex = m_resultsTableView->currentIndex();
    if (!proxyIndex.isValid()) {
        return std::nullopt;
    }
    const QModelIndex sourceIndex = m_proxyModel->mapToSource(proxyIndex);
    return m_tableModel->resultAt(sourceIndex.row());
}

void MainWindow::syncSelectionToDetailPanel() {
    const auto item = selectedSearchResult();
    if (!item.has_value()) {
        m_detailPanel->setResult(std::nullopt, false);
        return;
    }
    const bool fav = m_tableModel->isFavorite(item->id);
    m_detailPanel->setResult(item, fav);
}

void MainWindow::populateItemContextMenu(QMenu& menu, const TorrentResult& item) {
    const bool canGetMagnet = !resolveMagnetUri(item).isEmpty() || !item.detailUrl.trimmed().isEmpty();

    QAction* copyAction = menu.addAction(
        QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))), tr("Copy Magnet"));
    copyAction->setEnabled(canGetMagnet);
    connect(copyAction, &QAction::triggered, this, [this, selected = item]() { handleCopyMagnet(selected); });

    QAction* openClientAction =
        menu.addAction(QIcon::fromTheme(QStringLiteral("document-open-remote"),
                                        QIcon::fromTheme(QStringLiteral("internet-web-browser"),
                                                         QIcon(QStringLiteral(":/icons/external.svg")))),
                       tr("Open in BT Client"));
    openClientAction->setEnabled(canGetMagnet);
    connect(openClientAction, &QAction::triggered, this, [this, selected = item]() { handleOpenClient(selected); });

    QAction* downloadAction =
        menu.addAction(QIcon::fromTheme(QStringLiteral("download"), QIcon(QStringLiteral(":/icons/download.svg"))),
                       tr("Download .torrent"));
    downloadAction->setEnabled(!item.torrentDownloadUrl.trimmed().isEmpty() || !item.detailUrl.trimmed().isEmpty());
    connect(downloadAction, &QAction::triggered, this, [this, selected = item]() { handleDownloadTorrent(selected); });

    QAction* openWebAction = menu.addAction(
        QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg"))),
        tr("Open Webpage"));
    openWebAction->setEnabled(!item.detailUrl.trimmed().isEmpty());
    connect(openWebAction, &QAction::triggered, this, [this, selected = item]() { handleOpenDetailUrl(selected); });

    menu.addSeparator();

    const bool fav = m_tableModel->isFavorite(item.id);
    const QIcon favIcon = fav ? QIcon::fromTheme(QStringLiteral("starred-symbolic"),
                                                 QIcon::fromTheme(QStringLiteral("rating"),
                                                                  QIcon(QStringLiteral(":/icons/star_filled.svg"))))
                              : QIcon::fromTheme(QStringLiteral("non-starred-symbolic"),
                                                 QIcon::fromTheme(QStringLiteral("bookmarks"),
                                                                  QIcon(QStringLiteral(":/icons/star.svg"))));
    QAction* favAction = menu.addAction(favIcon, fav ? tr("Remove Favorite") : tr("Add to Favorites"));
    connect(favAction, &QAction::triggered, this, [this, selected = item]() { handleToggleFavorite(selected); });
}

void MainWindow::showResultsContextMenu(const QPoint& pos) {
    const QModelIndex index = m_resultsTableView->indexAt(pos);
    if (index.isValid()) {
        m_resultsTableView->selectRow(index.row());
    }

    const auto item = selectedSearchResult();
    if (!item.has_value()) {
        return;
    }

    QMenu menu(this);
    populateItemContextMenu(menu, *item);
    menu.exec(m_resultsTableView->viewport()->mapToGlobal(pos));
}

void MainWindow::showGroupedContextMenu(const QPoint& pos) {
    const QModelIndex index = m_groupedTreeView->indexAt(pos);
    if (!index.isValid()) {
        return;
    }

    m_groupedTreeView->setCurrentIndex(index);

    QMenu menu(this);
    if (m_groupedModel->isGroupIndex(index)) {
        const QModelIndex groupIdx = m_groupedModel->index(index.row(), 0);
        const QList<TorrentResult> items = m_groupedModel->groupResults(groupIdx);
        int magnetCount = 0;
        for (const TorrentResult& item : items) {
            if (!resolveMagnetUri(item).isEmpty()) {
                ++magnetCount;
            }
        }

        QAction* copyAllAction =
            menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))),
                           tr("Copy All Magnets in Group (%1)").arg(magnetCount));
        copyAllAction->setEnabled(magnetCount > 0);
        connect(copyAllAction, &QAction::triggered, this, [this, groupIdx]() { handleCopyGroupMagnets(groupIdx); });

        menu.addSeparator();

        const bool expanded = m_groupedTreeView->isExpanded(groupIdx);
        QAction* toggleExpandAction = menu.addAction(expanded ? tr("Collapse Group") : tr("Expand Group"));
        connect(toggleExpandAction, &QAction::triggered, this,
                [this, groupIdx, expanded]() { m_groupedTreeView->setExpanded(groupIdx, !expanded); });

        QAction* expandAllAction = menu.addAction(tr("Expand All"));
        connect(expandAllAction, &QAction::triggered, m_groupedTreeView, &QTreeView::expandAll);

        QAction* collapseAllAction = menu.addAction(tr("Collapse All"));
        connect(collapseAllAction, &QAction::triggered, m_groupedTreeView, &QTreeView::collapseAll);
    } else if (const auto item = m_groupedModel->resultForIndex(index); item.has_value()) {
        populateItemContextMenu(menu, *item);
    } else {
        return;
    }

    menu.exec(m_groupedTreeView->viewport()->mapToGlobal(pos));
}

void MainWindow::expandInitialGroupsIfCollapsed() {
    if (m_groupedTreeView == nullptr || m_groupedModel == nullptr) {
        return;
    }
    const int groups = m_groupedModel->groupCount();
    if (groups == 0) {
        return;
    }
    for (int i = 0; i < groups; ++i) {
        if (m_groupedTreeView->isExpanded(m_groupedModel->index(i, 0))) {
            return;
        }
    }
    const int toExpand = std::min(3, groups);
    for (int i = 0; i < toExpand; ++i) {
        m_groupedTreeView->setExpanded(m_groupedModel->index(i, 0), true);
    }
}

void MainWindow::updateEpisodeOrderButtonText() {
    if (m_episodeOrderButton == nullptr || m_groupedModel == nullptr) {
        return;
    }
    if (m_groupedModel->episodeSortOrder() == Qt::AscendingOrder) {
        m_episodeOrderButton->setText(tr("Episode \u2191"));
        m_episodeOrderButton->setToolTip(tr("Sort episodes ascending (click to toggle)"));
    } else {
        m_episodeOrderButton->setText(tr("Episode \u2193"));
        m_episodeOrderButton->setToolTip(tr("Sort episodes descending (click to toggle)"));
    }
}

void MainWindow::handleCopyGroupMagnets(const QModelIndex& groupIndex) {
    const QList<TorrentResult> items = m_groupedModel->groupResults(groupIndex);
    QStringList magnets;
    magnets.reserve(items.size());
    for (const TorrentResult& item : items) {
        if (const QString uri = resolveMagnetUri(item); !uri.isEmpty()) {
            magnets.append(uri);
        }
    }
    if (magnets.isEmpty()) {
        QMessageBox::warning(this, tr("Copy Magnet"), tr("No magnet links are available in this group."));
        return;
    }

    const QString groupLabel = m_groupedModel->groupName(groupIndex);
    if (!DisclaimerDialog::confirmCompliantAction(
            m_context.disclaimerService(), tr("copy %1 magnet link(s) from \"%2\"").arg(magnets.size()).arg(groupLabel),
            this)) {
        return;
    }

    if (QClipboard* clipboard = QApplication::clipboard(); clipboard != nullptr) {
        clipboard->setText(magnets.join(QLatin1Char('\n')));
    }
    m_statusMessageLabel->setText(tr("Copied %1 magnet link(s) from \"%2\".").arg(magnets.size()).arg(groupLabel));
}

void MainWindow::startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds) {
    m_activeQuery = rawQuery.trimmed();
    m_activeCategory = category;
    m_tabWidget->setCurrentIndex(0);
    m_context.searchOrchestrator().startSearch(m_activeQuery, category, selectedProviderIds, m_context.settings());
}

void MainWindow::openSettingsDialog(int initialTabIndex) {
    SettingsDialog dialog(m_context.settingsService(), m_context.authService(), m_context.httpClient(), this);

    if (initialTabIndex >= 0) {
        if (auto* tabs = dialog.findChild<QTabWidget*>(); tabs != nullptr && initialTabIndex < tabs->count()) {
            tabs->setCurrentIndex(initialTabIndex);
        }
    }

    connect(&dialog, &SettingsDialog::settingsApplied, this,
            [this](const AppSettings& updated) { m_context.applySettings(updated); });
    connect(&dialog, &SettingsDialog::clearMetadataCacheRequested, this, [this]() {
        m_context.metadataResolver().clearCache();
        m_statusMessageLabel->setText(tr("Metadata cache cleared."));
    });
    connect(&dialog, &SettingsDialog::resetDisclaimerRequested, this, [this]() {
        if (const auto res = m_context.disclaimerService().resetAcceptance(); res.has_value()) {
            m_context.disclaimerService().setActionReminderSuppressedForSession(false);
            m_statusMessageLabel->setText(tr("Disclaimer acceptance reset."));
        } else {
            m_statusMessageLabel->setText(res.error());
        }
    });
    connect(&dialog, &SettingsDialog::clearHistoryRequested, this, [this]() {
        if (const auto res = m_context.libraryRepository().clearHistory(); res.has_value()) {
            m_historyWidget->refresh();
            m_statusMessageLabel->setText(tr("Search history cleared."));
        } else {
            m_statusMessageLabel->setText(res.error());
        }
    });

    dialog.exec();
}

void MainWindow::handleCopyMagnet(const TorrentResult& item) {
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(), tr("copy this magnet link"), this)) {
        return;
    }

    if (!resolveMagnetUri(item).isEmpty()) {
        executeCopyMagnet(item);
        return;
    }

    m_statusMessageLabel->setText(tr("Resolving magnet link from %1...").arg(item.providerName));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                QMessageBox::warning(this, tr("Copy Magnet"),
                                     tr("Failed to resolve magnet link: %1").arg(resolved.error()));
                return;
            }
            m_tableModel->updateResult(*resolved);
            syncSelectionToDetailPanel();
            executeCopyMagnet(*resolved);
        });
}

void MainWindow::handleOpenClient(const TorrentResult& item) {
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(),
                                                  tr("open this magnet link in your BitTorrent client"), this)) {
        return;
    }

    if (!resolveMagnetUri(item).isEmpty()) {
        executeOpenClient(item);
        return;
    }

    m_statusMessageLabel->setText(tr("Resolving magnet link from %1...").arg(item.providerName));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                QMessageBox::warning(this, tr("Open in BT Client"),
                                     tr("Failed to resolve magnet link: %1").arg(resolved.error()));
                return;
            }
            m_tableModel->updateResult(*resolved);
            syncSelectionToDetailPanel();
            executeOpenClient(*resolved);
        });
}

void MainWindow::handleDownloadTorrent(const TorrentResult& item) {
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(), tr("download this .torrent file"),
                                                  this)) {
        return;
    }

    if (!item.torrentDownloadUrl.trimmed().isEmpty()) {
        executeDownloadTorrent(item);
        return;
    }

    m_statusMessageLabel->setText(tr("Resolving .torrent link from %1...").arg(item.providerName));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                QMessageBox::warning(this, tr("Download .torrent"),
                                     tr("Failed to resolve download link: %1").arg(resolved.error()));
                return;
            }
            m_tableModel->updateResult(*resolved);
            syncSelectionToDetailPanel();
            executeDownloadTorrent(*resolved);
        });
}

void MainWindow::handleOpenDetailUrl(const TorrentResult& item) {
    const QUrl url(item.detailUrl.trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        return;
    }
    QDesktopServices::openUrl(url);
}

void MainWindow::handleToggleFavorite(const TorrentResult& item) {
    auto& repo = m_context.libraryRepository();
    const bool currentlyFav = repo.isFavorite(item.id);
    if (currentlyFav) {
        if (auto res = repo.removeFavorite(item.id); !res.has_value()) {
            QMessageBox::warning(this, tr("Favorites"), tr("Failed to remove favorite: %1").arg(res.error()));
            return;
        }
        m_tableModel->setFavorite(item.id, false);
        m_groupedModel->setFavorite(item.id, false);
        m_detailPanel->setFavoriteState(false);
        m_statusMessageLabel->setText(tr("Removed from favorites."));
    } else {
        if (auto res = repo.addFavorite(item); !res.has_value()) {
            QMessageBox::warning(this, tr("Favorites"), tr("Failed to add favorite: %1").arg(res.error()));
            return;
        }
        m_tableModel->setFavorite(item.id, true);
        m_groupedModel->setFavorite(item.id, true);
        m_detailPanel->setFavoriteState(true);
        m_statusMessageLabel->setText(tr("Added to favorites."));
    }
    m_favoritesWidget->refresh();
}

void MainWindow::executeCopyMagnet(const TorrentResult& item) {
    const QString magnet = resolveMagnetUri(item);
    if (magnet.isEmpty()) {
        QMessageBox::warning(this, tr("Copy Magnet"), tr("No magnet link or InfoHash is available for this torrent."));
        return;
    }
    if (QClipboard* clipboard = QApplication::clipboard(); clipboard != nullptr) {
        clipboard->setText(magnet);
    }
    m_statusMessageLabel->setText(tr("Magnet link copied to clipboard."));
}

void MainWindow::executeOpenClient(const TorrentResult& item) {
    const QString magnet = resolveMagnetUri(item);
    if (magnet.isEmpty()) {
        QMessageBox::warning(this, tr("Open in BT Client"),
                             tr("No magnet link or InfoHash is available for this torrent."));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl(magnet))) {
        QMessageBox::warning(this, tr("Open in BT Client"),
                             tr("Could not launch an external BitTorrent client for this magnet link."));
    } else {
        m_statusMessageLabel->setText(tr("Opened magnet link in external BitTorrent client."));
    }
}

void MainWindow::executeDownloadTorrent(const TorrentResult& item) {
    if (item.torrentDownloadUrl.trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Download .torrent"),
                             tr("No direct .torrent download URL is available for this item."));
        return;
    }

    m_statusMessageLabel->setText(tr("Downloading .torrent file..."));
    m_context.searchOrchestrator().downloadTorrentFile(
        item, m_context.settings(), this, [this, title = item.title](std::expected<QByteArray, QString> data) {
            if (!data.has_value()) {
                QMessageBox::warning(this, tr("Download .torrent"),
                                     tr("Failed to download .torrent file: %1").arg(data.error()));
                m_statusMessageLabel->setText(tr("Torrent download failed."));
                return;
            }

            QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (defaultDir.isEmpty()) {
                defaultDir = QDir::homePath();
            }
            const QString suggestedPath = QDir(defaultDir).filePath(sanitizeFileName(title));

            const QString savePath = QFileDialog::getSaveFileName(this, tr("Save Torrent File"), suggestedPath,
                                                                  tr("BitTorrent Files (*.torrent);;All Files (*)"));
            if (savePath.isEmpty()) {
                m_statusMessageLabel->setText(tr("Save cancelled."));
                return;
            }

            QFile outFile(savePath);
            if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                QMessageBox::warning(this, tr("Save Torrent File"),
                                     tr("Could not write file: %1").arg(outFile.errorString()));
                return;
            }
            outFile.write(*data);
            outFile.close();
            m_statusMessageLabel->setText(tr("Saved .torrent file to %1").arg(savePath));
        });
}

void MainWindow::updateStatusSummary() {
    const int total = m_tableModel->rowCount();
    const int visible = m_proxyModel->rowCount();

    QString countText;
    if (total == visible) {
        countText = tr("%1 result(s)").arg(total);
    } else {
        countText = tr("%1 / %2 result(s)").arg(visible).arg(total);
    }

    QStringList tooltips;
    int errorCount = 0;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (it->isError) {
            ++errorCount;
        }
        tooltips.append(QStringLiteral("%1: %2").arg(providerDisplayName(it.key()), it->status));
    }

    m_statusCountLabel->setText(countText);
    m_statusCountLabel->setToolTip(tooltips.join(QLatin1Char('\n')));

    if (errorCount > 0) {
        m_statusErrorButton->setText(tr("%1 error(s)").arg(errorCount));
        QString errTooltip = tr("Click to view per-site search status and error details");
        if (!tooltips.isEmpty()) {
            errTooltip += QStringLiteral("\n\n") + tooltips.join(QLatin1Char('\n'));
        }
        m_statusErrorButton->setToolTip(errTooltip);
        m_statusErrorButton->setVisible(true);
    } else {
        m_statusErrorButton->setVisible(false);
    }
}

void MainWindow::updateErrorBanner() {
    if (m_errorBanner == nullptr) {
        return;
    }

    QStringList errorLines;
    bool hasAuthError = false;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (!it->isError) {
            continue;
        }
        if (isAuthRelatedError(it->status)) {
            hasAuthError = true;
        }
        errorLines.append(
            QStringLiteral("%1: %2").arg(providerDisplayName(it.key()), truncateSingleLine(it->status, 180)));
    }

    if (errorLines.isEmpty() || m_errorBannerDismissed) {
        m_errorBanner->setVisible(false);
        return;
    }

    QString bannerText;
    if (errorLines.size() <= 2) {
        bannerText = errorLines.join(QLatin1Char('\n'));
    } else {
        const qsizetype extra = errorLines.size() - 2;
        bannerText = QStringLiteral("%1\n%2\n%3")
                         .arg(errorLines.at(0), errorLines.at(1), tr("...and %1 more site error(s).").arg(extra));
    }

    m_errorBannerLabel->setText(bannerText);
    m_errorAuthButton->setVisible(hasAuthError);
    m_errorBanner->setVisible(true);
}

void MainWindow::updateErrorBannerPalette() {
    if (m_errorBanner == nullptr || m_updatingErrorPalette) {
        return;
    }

    m_updatingErrorPalette = true;
    QPalette pal = QApplication::palette();
    const QColor baseWindow = pal.color(QPalette::Window);
    const bool isDark = baseWindow.lightness() < 128;
    const QColor errorTint = isDark ? QColor(248, 113, 113) : QColor(220, 38, 38);
    pal.setColor(QPalette::Window, blendColors(baseWindow, errorTint, isDark ? 0.16 : 0.10));
    m_errorBanner->setPalette(pal);

    if (m_errorBannerIcon != nullptr) {
        m_errorBannerIcon->setPixmap(
            QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning))
                .pixmap(18, 18));
    }
    if (m_errorCloseButton != nullptr) {
        m_errorCloseButton->setIcon(
            QIcon::fromTheme(QStringLiteral("window-close"), style()->standardIcon(QStyle::SP_TitleBarCloseButton)));
    }
    if (m_statusErrorButton != nullptr) {
        m_statusErrorButton->setIcon(
            QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    }
    m_updatingErrorPalette = false;
}

void MainWindow::showSiteStatusDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Site Search Status"));
    dialog.setModal(true);
    dialog.resize(740, 440);

    auto* layout = new QVBoxLayout(&dialog);

    auto* table = new QTableWidget(0, 3, &dialog);
    table->setHorizontalHeaderLabels({tr("Site"), tr("Status"), tr("Details")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(true);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);

    struct RowEntry {
        QString siteName;
        QString status;
        bool isError = false;
    };
    QList<RowEntry> rows;
    rows.reserve(m_providerStatuses.size());
    bool hasAuthError = false;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (it->isError && isAuthRelatedError(it->status)) {
            hasAuthError = true;
        }
        rows.append(RowEntry{providerDisplayName(it.key()), it->status, it->isError});
    }
    std::ranges::stable_sort(rows, [](const RowEntry& a, const RowEntry& b) { return a.isError && !b.isError; });

    const bool darkPalette = QApplication::palette().color(QPalette::Window).lightness() < 128;
    const QColor errorColor = darkPalette ? QColor(248, 113, 113) : QColor(185, 28, 28);
    const QColor okColor = darkPalette ? QColor(74, 222, 128) : QColor(21, 128, 61);

    table->setRowCount(static_cast<int>(rows.size()));
    for (int i = 0; i < rows.size(); ++i) {
        const RowEntry& row = rows.at(i);
        auto* siteItem = new QTableWidgetItem(row.siteName);
        auto* stateItem = new QTableWidgetItem(row.isError ? tr("Error") : tr("OK"));
        stateItem->setForeground(row.isError ? errorColor : okColor);
        auto* detailItem = new QTableWidgetItem(row.status);
        detailItem->setToolTip(row.status);

        table->setItem(i, 0, siteItem);
        table->setItem(i, 1, stateItem);
        table->setItem(i, 2, detailItem);
    }
    layout->addWidget(table, 1);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    if (hasAuthError) {
        QPushButton* loginBtn = buttonBox->addButton(tr("Open Settings..."), QDialogButtonBox::ActionRole);
        connect(loginBtn, &QPushButton::clicked, &dialog, [this, &dialog]() {
            dialog.accept();
            openSettingsDialog(0);
        });
    }
    layout->addWidget(buttonBox);

    dialog.exec();
}

QString MainWindow::providerDisplayName(const QString& providerId) const {
    for (const SiteConfig& site : m_context.allConfiguredSites()) {
        if (site.id == providerId && !site.displayName.trimmed().isEmpty()) {
            return site.displayName.trimmed();
        }
    }
    if (const auto provider = m_context.searchOrchestrator().findProvider(providerId)) {
        if (!provider->displayName().trimmed().isEmpty()) {
            return provider->displayName().trimmed();
        }
    }
    return providerId;
}

void MainWindow::updateThemeMenuSelection(const QString& themeName) {
    const QString normalized = themeName.trimmed().toLower();
    if (normalized == QLatin1String("light")) {
        m_themeLightAction->setChecked(true);
    } else if (normalized == QLatin1String("dark")) {
        m_themeDarkAction->setChecked(true);
    } else {
        m_themeSystemAction->setChecked(true);
    }
}

void MainWindow::updateLanguageMenuSelection(const QString& langCode) {
    if (langCode == QLatin1String("en_US")) {
        m_langEnAction->setChecked(true);
    } else {
        m_langZhAction->setChecked(true);
    }
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/MainWindow.h"

#include "app/AboutDialog.h"
#include "app/ShortcutsDialog.h"
#include "app/SiteStatusDialog.h"
#include "app/ThemeManager.h"
#include "features/disclaimer/DisclaimerDialog.h"
#include "features/metadata/MetadataIdParser.h"
#include "features/search/TorrentResultDelegate.h"
#include "features/settings/SettingsDialog.h"

#include <QAbstractItemView>
#include <QAccessible>
#include <QAccessibleEvent>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QColor>
#include <QCoreApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QProgressBar>
#include <QPushButton>
#include <QRectF>
#include <QResizeEvent>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTableView>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

constexpr int kViewIndexTable = 0;
constexpr int kViewIndexGrouped = 1;
constexpr int kViewIndexEmpty = 2;

class ErrorBannerFrame final : public QFrame {
public:
    explicit ErrorBannerFrame(QWidget* parent = nullptr) : QFrame(parent) { setFrameShape(QFrame::NoFrame); }

protected:
    void paintEvent(QPaintEvent* event) override {
        QFrame::paintEvent(event);

        const QPalette pal = QApplication::palette();
        const QColor baseWindow = pal.color(QPalette::Window);
        const bool isDark = baseWindow.lightness() < 128;
        const QColor errorTint = isDark ? QColor(248, 113, 113) : QColor(220, 38, 38);
        const QColor bg = ThemeManager::blendColors(baseWindow, errorTint, isDark ? 0.16 : 0.09);
        const QColor border = ThemeManager::blendColors(pal.color(QPalette::Mid), errorTint, isDark ? 0.42 : 0.45);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setBrush(bg);
        painter.setPen(QPen(border, 1.0));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6.0, 6.0);
    }
};

class RoundedCardOverlay final : public QWidget {
public:
    explicit RoundedCardOverlay(QWidget* parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor windowColor = pal.color(QPalette::Window);
        const bool isDark = windowColor.lightness() < 128;
        const QColor borderColor =
            ThemeManager::blendColors(windowColor, pal.color(QPalette::Mid), isDark ? 0.55 : 0.45);

        const QRectF outerRect(rect());
        const QRectF borderRect = outerRect.adjusted(0.5, 0.5, -0.5, -0.5);

        QPainterPath cornerMask;
        cornerMask.setFillRule(Qt::OddEvenFill);
        cornerMask.addRect(outerRect);
        cornerMask.addRoundedRect(borderRect, 8.0, 8.0);
        painter.fillPath(cornerMask, windowColor);

        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(borderColor, 1.0));
        painter.drawRoundedRect(borderRect, 8.0, 8.0);
    }
};

class RoundedCardFrame final : public QFrame {
public:
    explicit RoundedCardFrame(QWidget* parent = nullptr) : QFrame(parent) {
        setFrameShape(QFrame::NoFrame);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->setSpacing(0);
        m_overlay = new RoundedCardOverlay(this);
    }

    void setContentWidget(QWidget* content) {
        if (auto* box = qobject_cast<QVBoxLayout*>(layout()); box != nullptr && content != nullptr) {
            box->addWidget(content, 1);
            m_overlay->raise();
        }
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QFrame::resizeEvent(event);
        if (m_overlay != nullptr) {
            m_overlay->setGeometry(rect());
            m_overlay->raise();
        }
    }

private:
    RoundedCardOverlay* m_overlay = nullptr;
};

class SubtleSplitterHandle final : public QSplitterHandle {
public:
    SubtleSplitterHandle(Qt::Orientation orientation, QSplitter* parent) : QSplitterHandle(orientation, parent) {
        setAttribute(Qt::WA_Hover, true);
    }

protected:
    bool event(QEvent* ev) override {
        if (ev != nullptr) {
            if (ev->type() == QEvent::HoverEnter) {
                m_hovered = true;
                update();
            } else if (ev->type() == QEvent::HoverLeave) {
                m_hovered = false;
                update();
            }
        }
        return QSplitterHandle::event(ev);
    }

    void mousePressEvent(QMouseEvent* ev) override {
        if (ev != nullptr && ev->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
        }
        QSplitterHandle::mousePressEvent(ev);
    }

    void mouseReleaseEvent(QMouseEvent* ev) override {
        if (m_pressed) {
            m_pressed = false;
            update();
        }
        QSplitterHandle::mouseReleaseEvent(ev);
    }

    void paintEvent(QPaintEvent* ev) override {
        Q_UNUSED(ev);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor windowColor = pal.color(QPalette::Window);
        const bool isDark = windowColor.lightness() < 128;

        QColor pillColor;
        if (m_pressed) {
            pillColor = pal.color(QPalette::Highlight);
        } else if (m_hovered) {
            pillColor = ThemeManager::blendColors(windowColor, pal.color(QPalette::Highlight), 0.72);
        } else {
            pillColor = ThemeManager::blendColors(windowColor, pal.color(QPalette::Text), isDark ? 0.22 : 0.18);
        }

        const qreal thickness = m_pressed ? 4.0 : 3.0;
        qreal length = 28.0;
        if (m_pressed) {
            length = 56.0;
        } else if (m_hovered) {
            length = 44.0;
        }
        const QPointF center = QRectF(rect()).center();

        QRectF pillRect;
        if (orientation() == Qt::Horizontal) {
            pillRect = QRectF(center.x() - thickness / 2.0, center.y() - length / 2.0, thickness, length);
        } else {
            pillRect = QRectF(center.x() - length / 2.0, center.y() - thickness / 2.0, length, thickness);
        }

        painter.setPen(Qt::NoPen);
        painter.setBrush(pillColor);
        painter.drawRoundedRect(pillRect, thickness / 2.0, thickness / 2.0);
    }

private:
    bool m_hovered = false;
    bool m_pressed = false;
};

class SubtleSplitter final : public QSplitter {
public:
    explicit SubtleSplitter(Qt::Orientation orientation, QWidget* parent = nullptr) : QSplitter(orientation, parent) {
        setHandleWidth(10);
    }

protected:
    QSplitterHandle* createHandle() override { return new SubtleSplitterHandle(orientation(), this); }
};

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

void announceAccessibleStatus(QWidget* widget, const QString& text) {
    if (widget == nullptr || !QAccessible::isActive()) {
        return;
    }
    widget->setAccessibleName(text);
    QAccessibleEvent event(widget, QAccessible::NameChanged);
    QAccessible::updateAccessibility(&event);
}

} // namespace

MainWindow::MainWindow(AppContext& context, QWidget* parent)
    : QMainWindow(parent), m_context(context), m_uiStateStore(context.settingsIniPath()) {
    ThemeManager::ensureResourcesInitialized();

    m_actionController = new TorrentActionController(m_context, this, this);

    setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));
    setAccessibleName(tr("BTSearcher Main Window"));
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
    restoreUiState();
    updateResultsEmptyState();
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
    m_groupedViewPreferred = enabled;
    if (m_resultsViewStack == nullptr) {
        return;
    }

    m_listViewButton->setChecked(!enabled);
    m_groupedViewButton->setChecked(enabled);
    if (m_toggleGroupedViewAction != nullptr) {
        m_toggleGroupedViewAction->setChecked(enabled);
    }

    m_episodeOrderButton->setVisible(enabled);
    m_expandAllButton->setVisible(enabled);
    m_collapseAllButton->setVisible(enabled);
    if (m_viewControlsWidget != nullptr) {
        m_viewControlsWidget->adjustSize();
    }
    if (m_tabWidget != nullptr && m_tabWidget->tabBar() != nullptr) {
        m_tabWidget->tabBar()->updateGeometry();
    }

    if (enabled) {
        m_groupedModel->rebuildNow();
        expandInitialGroupsIfCollapsed();
    }
    updateResultsEmptyState();
    syncSelectionToDetailPanel();
}

bool MainWindow::isGroupedViewEnabled() const noexcept {
    return m_groupedViewPreferred;
}

void MainWindow::setupMenus() {
    m_fileMenu = menuBar()->addMenu(QString());
    m_focusSearchAction = m_fileMenu->addAction(
        QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))), QString());
    m_focusSearchAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+F")), QKeySequence(QStringLiteral("Ctrl+L"))});

    m_focusFilterAction = m_fileMenu->addAction(
        QIcon::fromTheme(QStringLiteral("view-filter"), QIcon(QStringLiteral(":/icons/filter.svg"))), QString());
    m_focusFilterAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));

    m_refreshSearchAction = m_fileMenu->addAction(QIcon::fromTheme(QStringLiteral("view-refresh")), QString());
    m_refreshSearchAction->setShortcut(QKeySequence(Qt::Key_F5));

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
    m_toggleDetailPanelAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+D")));

    m_toggleGroupedViewAction = m_viewMenu->addAction(QString());
    m_toggleGroupedViewAction->setCheckable(true);
    m_toggleGroupedViewAction->setChecked(false);
    m_toggleGroupedViewAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));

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
    m_shortcutsAction = m_helpMenu->addAction(QIcon::fromTheme(QStringLiteral("configure-shortcuts")), QString());
    m_shortcutsAction->setShortcut(QKeySequence(Qt::Key_F1));
    m_disclaimerAction = m_helpMenu->addAction(
        QIcon::fromTheme(QStringLiteral("dialog-warning"), QIcon(QStringLiteral(":/icons/warning.svg"))), QString());
    m_aboutAction = m_helpMenu->addAction(
        QIcon::fromTheme(QStringLiteral("help-about"), QIcon(QStringLiteral(":/icons/app.svg"))), QString());
}

void MainWindow::setupCentralUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(8, 6, 8, 4);
    rootLayout->setSpacing(6);

    m_searchBar = new SearchBarWidget(central);
    rootLayout->addWidget(m_searchBar);

    m_tabWidget = new QTabWidget(central);
    m_tabWidget->setAccessibleName(tr("Main views"));
    m_tabWidget->setDocumentMode(true);

    // Compact view-mode controls in the tab bar top-right corner (visible on Tab 0 only)
    m_viewControlsWidget = new QWidget(m_tabWidget);
    auto* viewBarLayout = new QHBoxLayout(m_viewControlsWidget);
    viewBarLayout->setContentsMargins(0, 0, 0, 2);
    viewBarLayout->setSpacing(2);

    m_viewModeButtonGroup = new QButtonGroup(this);
    m_viewModeButtonGroup->setExclusive(true);

    m_listViewButton = new QToolButton(m_viewControlsWidget);
    m_listViewButton->setCheckable(true);
    m_listViewButton->setChecked(true);
    m_listViewButton->setAutoRaise(true);
    m_listViewButton->setIconSize(QSize(15, 15));
    m_listViewButton->setAccessibleName(tr("List view"));
    m_listViewButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_viewModeButtonGroup->addButton(m_listViewButton, 0);
    viewBarLayout->addWidget(m_listViewButton);

    m_groupedViewButton = new QToolButton(m_viewControlsWidget);
    m_groupedViewButton->setCheckable(true);
    m_groupedViewButton->setAutoRaise(true);
    m_groupedViewButton->setIconSize(QSize(15, 15));
    m_groupedViewButton->setAccessibleName(tr("Grouped view"));
    m_groupedViewButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_viewModeButtonGroup->addButton(m_groupedViewButton, 1);
    viewBarLayout->addWidget(m_groupedViewButton);

    m_episodeOrderButton = new QToolButton(m_viewControlsWidget);
    m_episodeOrderButton->setAutoRaise(true);
    m_episodeOrderButton->setVisible(false);
    viewBarLayout->addWidget(m_episodeOrderButton);

    m_expandAllButton = new QToolButton(m_viewControlsWidget);
    m_expandAllButton->setAutoRaise(true);
    m_expandAllButton->setVisible(false);
    viewBarLayout->addWidget(m_expandAllButton);

    m_collapseAllButton = new QToolButton(m_viewControlsWidget);
    m_collapseAllButton->setAutoRaise(true);
    m_collapseAllButton->setVisible(false);
    viewBarLayout->addWidget(m_collapseAllButton);

    m_detailPanelButton = new QToolButton(m_viewControlsWidget);
    m_detailPanelButton->setCheckable(true);
    m_detailPanelButton->setChecked(true);
    m_detailPanelButton->setAutoRaise(true);
    m_detailPanelButton->setIconSize(QSize(15, 15));
    m_detailPanelButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_detailPanelButton->setAccessibleName(tr("Toggle detail panel"));
    viewBarLayout->addWidget(m_detailPanelButton);

    m_tabWidget->setCornerWidget(m_viewControlsWidget, Qt::TopRightCorner);

    // Tab 0: Search Results
    auto* resultsTab = new QWidget(m_tabWidget);
    auto* resultsLayout = new QVBoxLayout(resultsTab);
    resultsLayout->setContentsMargins(0, 6, 0, 0);
    resultsLayout->setSpacing(6);

    m_filterSortBar = new FilterSortBarWidget(resultsTab);
    resultsLayout->addWidget(m_filterSortBar);

    // Inline native error/warning banner (single-line compact)
    m_errorBanner = new ErrorBannerFrame(resultsTab);
    m_errorBanner->setObjectName(QStringLiteral("errorBanner"));
    m_errorBanner->setVisible(false);

    auto* errorBannerLayout = new QHBoxLayout(m_errorBanner);
    errorBannerLayout->setContentsMargins(10, 4, 6, 4);
    errorBannerLayout->setSpacing(8);

    m_errorBannerIcon = new QLabel(m_errorBanner);
    m_errorBannerIcon->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorBannerIcon, 0, Qt::AlignVCenter);

    m_errorBannerLabel = new QLabel(m_errorBanner);
    m_errorBannerLabel->setWordWrap(false);
    m_errorBannerLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_errorBannerLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    errorBannerLayout->addWidget(m_errorBannerLabel, 1, Qt::AlignVCenter);

    m_errorDetailsButton = new QPushButton(m_errorBanner);
    m_errorDetailsButton->setFlat(true);
    m_errorDetailsButton->setAutoDefault(false);
    m_errorDetailsButton->setCursor(Qt::PointingHandCursor);
    m_errorDetailsButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorDetailsButton, 0, Qt::AlignVCenter);

    m_errorCloseButton = new QToolButton(m_errorBanner);
    m_errorCloseButton->setAutoRaise(true);
    m_errorCloseButton->setAccessibleName(tr("Dismiss site error banner"));
    m_errorCloseButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    errorBannerLayout->addWidget(m_errorCloseButton, 0, Qt::AlignVCenter);

    resultsLayout->addWidget(m_errorBanner);

    m_resultsSplitter = new SubtleSplitter(Qt::Horizontal, resultsTab);
    m_resultsSplitter->setChildrenCollapsible(false);

    m_tableModel = new TorrentTableModel(this);
    m_tableModel->setDeduplicateResults(true);
    m_proxyModel = new TorrentProxyModel(this);
    m_proxyModel->setSourceModel(m_tableModel);
    m_proxyModel->setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    m_proxyModel->setSecondarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);

    m_groupedModel = new SubtitleGroupTreeModel(this);
    m_groupedModel->setSourceProxyModel(m_proxyModel);

    auto* resultsCard = new RoundedCardFrame(m_resultsSplitter);
    m_resultsViewStack = new QStackedWidget(resultsCard);
    resultsCard->setContentWidget(m_resultsViewStack);

    m_resultsTableView = new QTableView(m_resultsViewStack);
    m_resultsTableView->setAccessibleName(tr("Search results table"));
    m_resultsTableView->setModel(m_proxyModel);
    m_resultsTableView->setItemDelegate(new TorrentResultDelegate(m_resultsTableView));
    m_resultsTableView->setFrameShape(QFrame::NoFrame);
    m_resultsTableView->setShowGrid(false);
    m_resultsTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_resultsTableView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_resultsTableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_resultsTableView->setAlternatingRowColors(true);
    m_resultsTableView->setSortingEnabled(true);
    m_resultsTableView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_resultsTableView->setWordWrap(false);
    m_resultsTableView->verticalHeader()->setVisible(false);
    m_resultsTableView->verticalHeader()->setDefaultSectionSize(m_resultsTableView->fontMetrics().height() + 14);
    m_resultsTableView->horizontalHeader()->setMinimumSectionSize(44);
    m_resultsTableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_resultsTableView->horizontalHeader()->setSectionResizeMode(TorrentTableModel::ColTitle, QHeaderView::Stretch);
    m_resultsTableView->horizontalHeader()->setStretchLastSection(false);
    m_resultsTableView->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_resultsTableView->horizontalHeader()->setSortIndicator(TorrentTableModel::ColSeeders, Qt::DescendingOrder);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSite, 124);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColVersion, 72);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSize, 88);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColSeeders, 88);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColUploadTime, 96);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColRating, 56);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColVideoQuality, 108);
    m_resultsTableView->setColumnWidth(TorrentTableModel::ColAudioQuality, 96);
    m_resultsTableView->setColumnHidden(TorrentTableModel::ColVersion, true);
    m_resultsTableView->setColumnHidden(TorrentTableModel::ColAudioQuality, true);

    m_groupedTreeView = new QTreeView(m_resultsViewStack);
    m_groupedTreeView->setAccessibleName(tr("Grouped search results tree"));
    m_groupedTreeView->setModel(m_groupedModel);
    m_groupedTreeView->setItemDelegate(new TorrentResultDelegate(m_groupedTreeView));
    m_groupedTreeView->setFrameShape(QFrame::NoFrame);
    m_groupedTreeView->setAlternatingRowColors(true);
    m_groupedTreeView->setUniformRowHeights(true);
    m_groupedTreeView->setAnimated(true);
    m_groupedTreeView->setRootIsDecorated(true);
    m_groupedTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_groupedTreeView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_groupedTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_groupedTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_groupedTreeView->header()->setMinimumSectionSize(44);
    m_groupedTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_groupedTreeView->header()->setSectionResizeMode(SubtitleGroupTreeModel::ColGroupOrTitle, QHeaderView::Stretch);
    m_groupedTreeView->header()->setStretchLastSection(false);
    m_groupedTreeView->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColEpisode, 76);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSite, 130);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSize, 88);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColSeeders, 88);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColVideoQuality, 106);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColAudioQuality, 96);
    m_groupedTreeView->setColumnWidth(SubtitleGroupTreeModel::ColUploadTime, 96);
    m_groupedTreeView->setColumnHidden(SubtitleGroupTreeModel::ColAudioQuality, true);

    // Native empty state page (index 2)
    m_emptyStatePage = new QFrame(m_resultsViewStack);
    static_cast<QFrame*>(m_emptyStatePage)->setFrameShape(QFrame::NoFrame);
    auto* emptyLayout = new QVBoxLayout(m_emptyStatePage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setSpacing(8);
    m_emptyTitleLabel = new QLabel(m_emptyStatePage);
    m_emptyTitleLabel->setAlignment(Qt::AlignCenter);
    QFont emptyTitleFont = m_emptyTitleLabel->font();
    emptyTitleFont.setBold(true);
    emptyTitleFont.setPointSize(emptyTitleFont.pointSize() + 3);
    m_emptyTitleLabel->setFont(emptyTitleFont);
    m_emptySubtitleLabel = new QLabel(m_emptyStatePage);
    m_emptySubtitleLabel->setAlignment(Qt::AlignCenter);
    m_emptySubtitleLabel->setWordWrap(true);
    m_emptySubtitleLabel->setForegroundRole(QPalette::PlaceholderText);
    m_emptyResetFilterButton = new QPushButton(m_emptyStatePage);
    m_emptyResetFilterButton->setVisible(false);
    emptyLayout->addWidget(m_emptyTitleLabel);
    emptyLayout->addWidget(m_emptySubtitleLabel);
    emptyLayout->addWidget(m_emptyResetFilterButton, 0, Qt::AlignCenter);

    m_resultsViewStack->addWidget(m_resultsTableView);
    m_resultsViewStack->addWidget(m_groupedTreeView);
    m_resultsViewStack->addWidget(m_emptyStatePage);

    m_detailPanel = new DetailPanelWidget(m_context.httpClient(), m_resultsSplitter);

    m_resultsSplitter->addWidget(resultsCard);
    m_resultsSplitter->addWidget(m_detailPanel);
    m_resultsSplitter->setStretchFactor(0, 3);
    m_resultsSplitter->setStretchFactor(1, 1);
    m_resultsSplitter->setSizes({920, 340});

    resultsLayout->addWidget(m_resultsSplitter, 1);
    m_tabWidget->addTab(resultsTab, QString());

    // Tab 1: Favorites
    m_favoritesWidget = new FavoritesWidget(m_context.libraryRepository(), m_tabWidget);
    m_tabWidget->addTab(m_favoritesWidget, QString());

    // Tab 2: Search History
    m_historyWidget = new HistoryWidget(m_context.libraryRepository(), m_tabWidget);
    m_tabWidget->addTab(m_historyWidget, QString());

    rootLayout->addWidget(m_tabWidget, 1);

    // Subtle bottom Disclaimer strip
    m_disclaimerBanner = new DisclaimerBanner(central);
    rootLayout->addWidget(m_disclaimerBanner);

    setCentralWidget(central);

    // Status bar
    m_statusMessageLabel = new QLabel(this);
    m_statusProgressBar = new QProgressBar(this);
    m_statusProgressBar->setRange(0, 0);
    m_statusProgressBar->setFixedWidth(110);
    m_statusProgressBar->setTextVisible(false);
    m_statusProgressBar->setAccessibleName(tr("Search in progress"));
    m_statusProgressBar->setVisible(false);

    m_statusCountLabel = new QLabel(this);
    m_statusCountLabel->setForegroundRole(QPalette::PlaceholderText);
    m_statusCountLabel->setVisible(false);

    m_statusErrorButton = new QToolButton(this);
    m_statusErrorButton->setAutoRaise(true);
    m_statusErrorButton->setAccessibleName(tr("View site errors"));
    m_statusErrorButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_statusErrorButton->setVisible(false);

    statusBar()->addWidget(m_statusMessageLabel, 1);
    statusBar()->addPermanentWidget(m_statusProgressBar);
    statusBar()->addPermanentWidget(m_statusCountLabel);
    statusBar()->addPermanentWidget(m_statusErrorButton);

    updateIcons();
    updateViewControlsVisibility();
    updateErrorBannerPalette();
}

void MainWindow::setupConnections() {
    // Menus
    connect(m_focusSearchAction, &QAction::triggered, m_searchBar, &SearchBarWidget::focusSearchInput);
    connect(m_focusFilterAction, &QAction::triggered, this, [this]() {
        m_tabWidget->setCurrentIndex(0);
        if (!m_filterSortBar->isVisible()) {
            m_toggleFilterBarAction->setChecked(true);
        }
        m_filterSortBar->focusKeywordFilter();
    });
    connect(m_refreshSearchAction, &QAction::triggered, this, [this]() {
        const QString query = !m_searchBar->queryText().isEmpty() ? m_searchBar->queryText() : m_activeQuery;
        if (!query.isEmpty()) {
            startSearch(query, m_searchBar->selectedCategory(), m_searchBar->selectedProviderIds());
        }
    });
    connect(m_cancelSearchAction, &QAction::triggered, &m_context.searchOrchestrator(),
            &SearchOrchestrator::cancelSearch);
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    connect(m_toggleFilterBarAction, &QAction::toggled, m_filterSortBar, &QWidget::setVisible);
    connect(m_toggleDetailPanelAction, &QAction::toggled, this, [this](bool checked) {
        m_detailPanelPreferred = checked;
        if (m_detailPanelButton != nullptr && m_detailPanelButton->isChecked() != checked) {
            const QSignalBlocker blocker(m_detailPanelButton);
            m_detailPanelButton->setChecked(checked);
        }
        m_detailPanel->setVisible(checked);
        if (checked) {
            ensureDetailPanelSplitterWidth();
        }
    });
    connect(m_detailPanelButton, &QToolButton::toggled, m_toggleDetailPanelAction, &QAction::setChecked);
    connect(m_toggleGroupedViewAction, &QAction::toggled, this, &MainWindow::setGroupedViewEnabled);
    connect(m_tabWidget, &QTabWidget::currentChanged, this, [this](int) { updateViewControlsVisibility(); });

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
        setStatusAnnouncement(tr("Metadata cache cleared."));
    });

    connect(m_shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcutsDialog);
    connect(m_disclaimerAction, &QAction::triggered, this, [this]() { DisclaimerDialog::showDetails(this); });
    connect(m_aboutAction, &QAction::triggered, this, [this]() {
        AboutDialog dialog(this);
        dialog.exec();
    });

    // Action controller feedback
    connect(m_actionController, &TorrentActionController::statusMessage, this, &MainWindow::setStatusAnnouncement);
    connect(m_actionController, &TorrentActionController::resultUpdated, this, [this](const TorrentResult& updated) {
        m_tableModel->updateResult(updated);
        syncSelectionToDetailPanel();
    });
    connect(m_actionController, &TorrentActionController::favoriteChanged, this,
            [this](const QString& itemId, bool isFav) {
                m_tableModel->setFavorite(itemId, isFav);
                m_groupedModel->setFavorite(itemId, isFav);
                if (const auto sel = selectedSearchResult(); sel.has_value() && sel->id == itemId) {
                    m_detailPanel->setFavoriteState(isFav);
                }
                m_favoritesWidget->refresh();
            });

    // Empty state reset button
    connect(m_emptyResetFilterButton, &QPushButton::clicked, m_filterSortBar, &FilterSortBarWidget::resetFilters);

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
                updateResultsEmptyState();
                updateStatusSummary();
            });

    connect(m_proxyModel, &TorrentProxyModel::primarySortChanged, m_filterSortBar,
            &FilterSortBarWidget::syncPrimarySort);

    // View mode toolbar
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

    // Table & tree interactions
    connect(m_resultsTableView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection&, const QItemSelection&) { syncSelectionToDetailPanel(); });
    connect(m_resultsTableView, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        if (const auto item = selectedSearchResult(); item.has_value()) {
            m_actionController->copyMagnet(*item);
        }
    });
    connect(m_resultsTableView, &QWidget::customContextMenuRequested, this, &MainWindow::showResultsContextMenu);
    connect(m_resultsTableView->horizontalHeader(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showHeaderColumnsMenu(m_resultsTableView->horizontalHeader(), pos); });

    connect(m_groupedTreeView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection&, const QItemSelection&) { syncSelectionToDetailPanel(); });
    connect(m_groupedTreeView, &QTreeView::doubleClicked, this, [this](const QModelIndex& index) {
        if (m_groupedModel->isGroupIndex(index)) {
            return;
        }
        if (const auto item = m_groupedModel->resultForIndex(index); item.has_value()) {
            m_actionController->copyMagnet(*item);
        }
    });
    connect(m_groupedTreeView, &QWidget::customContextMenuRequested, this, &MainWindow::showGroupedContextMenu);
    connect(m_groupedTreeView->header(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showHeaderColumnsMenu(m_groupedTreeView->header(), pos); });
    connect(m_groupedModel, &QAbstractItemModel::modelReset, this, [this]() {
        if (isGroupedViewEnabled()) {
            expandInitialGroupsIfCollapsed();
        }
    });

    // Keep empty state, detail panel visibility, and status counts in sync with direct or orchestrated model updates.
    auto syncAfterTableChange = [this]() {
        updateResultsEmptyState();
        updateDetailPanelVisibility();
        updateStatusSummary();
    };
    connect(m_tableModel, &QAbstractItemModel::rowsInserted, this, syncAfterTableChange);
    connect(m_tableModel, &QAbstractItemModel::rowsRemoved, this, syncAfterTableChange);
    connect(m_tableModel, &QAbstractItemModel::modelReset, this, syncAfterTableChange);

    // Detail panel actions
    connect(m_detailPanel, &DetailPanelWidget::copyMagnetRequested, m_actionController,
            &TorrentActionController::copyMagnet);
    connect(m_detailPanel, &DetailPanelWidget::openClientRequested, m_actionController,
            &TorrentActionController::openInClient);
    connect(m_detailPanel, &DetailPanelWidget::downloadTorrentRequested, m_actionController,
            &TorrentActionController::downloadTorrent);
    connect(m_detailPanel, &DetailPanelWidget::openDetailUrlRequested, m_actionController,
            &TorrentActionController::openDetailUrl);
    connect(m_detailPanel, &DetailPanelWidget::toggleFavoriteRequested, m_actionController,
            &TorrentActionController::toggleFavorite);

    // Favorites actions
    connect(m_favoritesWidget, &FavoritesWidget::copyMagnetRequested, m_actionController,
            &TorrentActionController::copyMagnet);
    connect(m_favoritesWidget, &FavoritesWidget::openClientRequested, m_actionController,
            &TorrentActionController::openInClient);
    connect(m_favoritesWidget, &FavoritesWidget::downloadTorrentRequested, m_actionController,
            &TorrentActionController::downloadTorrent);
    connect(m_favoritesWidget, &FavoritesWidget::openDetailUrlRequested, m_actionController,
            &TorrentActionController::openDetailUrl);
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

    // Error banner & status bar
    connect(m_errorDetailsButton, &QPushButton::clicked, this, &MainWindow::showSiteStatusDialog);
    connect(m_errorCloseButton, &QToolButton::clicked, this, [this]() {
        m_errorBannerDismissed = true;
        m_errorBanner->setVisible(false);
    });
    connect(m_statusErrorButton, &QToolButton::clicked, this, &MainWindow::showSiteStatusDialog);

    // SearchOrchestrator signals
    auto& orchestrator = m_context.searchOrchestrator();
    connect(&orchestrator, &SearchOrchestrator::searchStarted, this, [this](const QString& rawQuery) {
        m_hasSearched = true;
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
        m_statusProgressBar->setVisible(true);
        setStatusAnnouncement(tr("Searching for \"%1\"...").arg(rawQuery));
        updateErrorBanner();
        updateResultsEmptyState();
        updateStatusSummary();
        if (isGroupedViewEnabled()) {
            m_groupedModel->rebuildNow();
            expandInitialGroupsIfCollapsed();
        }
    });

    connect(&orchestrator, &SearchOrchestrator::metadataDetected, this, [this](const ParsedMetadataId& id) {
        m_activeMetadataId = id.normalizedId;
        setStatusAnnouncement(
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
        setStatusAnnouncement(tr("Resolved metadata: %1").arg(summary));
    });

    connect(&orchestrator, &SearchOrchestrator::metadataWarning, this,
            [this](const QString& msg) { setStatusAnnouncement(tr("Metadata lookup warning: %1").arg(msg)); });

    connect(&orchestrator, &SearchOrchestrator::providerResultsReady, this,
            [this](const QString&, const QList<TorrentResult>& results) {
                m_tableModel->appendResults(results);
                updateResultsEmptyState();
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
        m_statusProgressBar->setVisible(false);

        if (!m_activeQuery.isEmpty()) {
            if (const auto res = m_context.libraryRepository().addHistory(m_activeQuery, m_activeCategory,
                                                                          m_activeMetadataId, totalCount);
                res.has_value()) {
                m_historyWidget->refresh();
            }
        }

        if (totalCount == 0) {
            setStatusAnnouncement(tr("No results found"));
        } else {
            setStatusAnnouncement(tr("Search complete"));
        }
        updateErrorBanner();
        updateResultsEmptyState();
        updateDetailPanelVisibility();
        updateStatusSummary();
        if (isGroupedViewEnabled()) {
            m_groupedModel->rebuildNow();
            expandInitialGroupsIfCollapsed();
        }
    });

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
        const QList<TorrentResult> items = selectedSearchResults();
        if (items.size() > 1) {
            m_actionController->copyMagnetsBatch(items);
        } else if (items.size() == 1) {
            m_actionController->copyMagnet(items.first());
        }
    });

    auto* treeCopyShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_groupedTreeView);
    treeCopyShortcut->setContext(Qt::WidgetShortcut);
    connect(treeCopyShortcut, &QShortcut::activated, this, [this]() {
        if (const auto item = selectedSearchResult(); item.has_value()) {
            m_actionController->copyMagnet(*item);
        }
    });

    auto* openClientShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+O")), this);
    connect(openClientShortcut, &QShortcut::activated, this, [this]() {
        if (m_tabWidget->currentIndex() == 0) {
            if (const auto item = selectedSearchResult(); item.has_value()) {
                m_actionController->openInClient(*item);
            }
        }
    });

    auto* tableReturn = new QShortcut(QKeySequence(Qt::Key_Return), m_resultsTableView);
    tableReturn->setContext(Qt::WidgetShortcut);
    connect(tableReturn, &QShortcut::activated, this, &MainWindow::activateCurrentResult);

    auto* tableEnter = new QShortcut(QKeySequence(Qt::Key_Enter), m_resultsTableView);
    tableEnter->setContext(Qt::WidgetShortcut);
    connect(tableEnter, &QShortcut::activated, this, &MainWindow::activateCurrentResult);

    auto* treeReturn = new QShortcut(QKeySequence(Qt::Key_Return), m_groupedTreeView);
    treeReturn->setContext(Qt::WidgetShortcut);
    connect(treeReturn, &QShortcut::activated, this, &MainWindow::activateCurrentResult);

    auto* favShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+D")), this);
    connect(favShortcut, &QShortcut::activated, this, [this]() {
        if (m_tabWidget->currentIndex() == 0) {
            if (const auto item = selectedSearchResult(); item.has_value()) {
                m_actionController->toggleFavorite(*item);
            }
        }
    });

    auto* tab1 = new QShortcut(QKeySequence(QStringLiteral("Ctrl+1")), this);
    connect(tab1, &QShortcut::activated, this, [this]() { m_tabWidget->setCurrentIndex(0); });
    auto* tab2 = new QShortcut(QKeySequence(QStringLiteral("Ctrl+2")), this);
    connect(tab2, &QShortcut::activated, this, [this]() { m_tabWidget->setCurrentIndex(1); });
    auto* tab3 = new QShortcut(QKeySequence(QStringLiteral("Ctrl+3")), this);
    connect(tab3, &QShortcut::activated, this, [this]() { m_tabWidget->setCurrentIndex(2); });

    auto* escBanner = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escBanner, &QShortcut::activated, this, [this]() {
        if (m_context.searchOrchestrator().isSearching()) {
            m_context.searchOrchestrator().cancelSearch();
        } else if (m_errorBanner->isVisible()) {
            m_errorBannerDismissed = true;
            m_errorBanner->setVisible(false);
        }
    });
}

void MainWindow::restoreUiState() {
    const UiStateSnapshot state = m_uiStateStore.load();
    if (!state.windowGeometry.isEmpty()) {
        restoreGeometry(state.windowGeometry);
    }
    if (!state.splitterState.isEmpty()) {
        m_lastValidSplitterState = state.splitterState;
        m_resultsSplitter->restoreState(state.splitterState);
    }
    for (int col = 1; col < state.tableColumnWidths.size() && col < TorrentTableModel::ColCount; ++col) {
        m_resultsTableView->setColumnWidth(col, state.tableColumnWidths.at(col));
    }
    m_toggleFilterBarAction->setChecked(state.filterBarVisible);
    m_filterSortBar->setVisible(state.filterBarVisible);
    m_filterSortBar->setExpanded(state.filterBarExpanded);
    m_detailPanelPreferred = state.detailPanelVisible;
    {
        const QSignalBlocker blocker(m_toggleDetailPanelAction);
        m_toggleDetailPanelAction->setChecked(m_detailPanelPreferred);
    }
    if (m_detailPanelButton != nullptr) {
        const QSignalBlocker blocker(m_detailPanelButton);
        m_detailPanelButton->setChecked(m_detailPanelPreferred);
    }
    updateDetailPanelVisibility();
    setGroupedViewEnabled(state.groupedViewEnabled);
}

void MainWindow::saveUiState() {
    UiStateSnapshot state;
    state.windowGeometry = saveGeometry();
    const QList<int> splitSizes = m_resultsSplitter->sizes();
    if (m_detailPanel != nullptr && m_detailPanel->isVisible() && splitSizes.size() >= 2 &&
        splitSizes.at(1) >= m_detailPanel->minimumWidth()) {
        m_lastValidSplitterState = m_resultsSplitter->saveState();
    }
    state.splitterState =
        !m_lastValidSplitterState.isEmpty() ? m_lastValidSplitterState : m_resultsSplitter->saveState();
    state.filterBarVisible = !m_filterSortBar->isHidden();
    state.filterBarExpanded = m_filterSortBar->isExpanded();
    state.detailPanelVisible = m_detailPanelPreferred;
    state.groupedViewEnabled = isGroupedViewEnabled();
    state.tableColumnWidths.reserve(TorrentTableModel::ColCount);
    for (int col = 0; col < TorrentTableModel::ColCount; ++col) {
        state.tableColumnWidths.append(m_resultsTableView->columnWidth(col));
    }
    m_uiStateStore.save(state);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveUiState();
    QMainWindow::closeEvent(event);
}

void MainWindow::showShortcutsDialog() {
    ShortcutsDialog dialog(this);
    dialog.exec();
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
    updateIcons();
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
    m_focusFilterAction->setText(tr("Focus &Quick Filter"));
    m_refreshSearchAction->setText(tr("&Re-run Search"));
    m_cancelSearchAction->setText(tr("&Cancel Search"));
    m_quitAction->setText(tr("&Quit"));

    m_viewMenu->setTitle(tr("&View"));
    m_toggleFilterBarAction->setText(tr("Show &Filter && Sort Bar"));
    m_toggleDetailPanelAction->setText(tr("Show &Detail Panel"));
    m_toggleGroupedViewAction->setText(tr("&Group by Release Group"));
    m_themeMenu->setTitle(tr("&Theme"));
    m_themeSystemAction->setText(tr("Follow System"));
    m_themeLightAction->setText(tr("Light"));
    m_themeDarkAction->setText(tr("Dark"));
    m_languageMenu->setTitle(tr("&Language"));

    m_toolsMenu->setTitle(tr("&Tools"));
    m_settingsAction->setText(tr("&Settings..."));
    m_clearCacheAction->setText(tr("Clear &Metadata Cache"));

    m_helpMenu->setTitle(tr("&Help"));
    m_shortcutsAction->setText(tr("&Keyboard Shortcuts..."));
    m_disclaimerAction->setText(tr("Legal &Disclaimer..."));
    m_aboutAction->setText(tr("&About BTSearcher..."));

    m_tabWidget->setTabText(0, tr("Search Results"));
    m_tabWidget->setTabText(1, tr("Favorites"));
    m_tabWidget->setTabText(2, tr("Search History"));

    m_errorDetailsButton->setText(tr("View Details"));
    m_errorCloseButton->setToolTip(tr("Dismiss"));

    m_listViewButton->setText(tr("List"));
    m_groupedViewButton->setText(tr("By Group"));
    m_expandAllButton->setText(tr("Expand All"));
    m_collapseAllButton->setText(tr("Collapse All"));
    if (m_detailPanelButton != nullptr) {
        m_detailPanelButton->setText(tr("Details"));
        m_detailPanelButton->setToolTip(tr("Show or hide detail panel (Ctrl+Shift+D)"));
    }
    m_emptyResetFilterButton->setText(tr("Reset Filters"));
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
    updateResultsEmptyState();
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
            updateIcons();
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

QList<TorrentResult> MainWindow::selectedSearchResults() const {
    if (isGroupedViewEnabled()) {
        if (const auto single = selectedSearchResult(); single.has_value()) {
            return {*single};
        }
        return {};
    }

    QList<TorrentResult> selected;
    if (const QItemSelectionModel* selModel = m_resultsTableView->selectionModel()) {
        const QModelIndexList rows = selModel->selectedRows();
        selected.reserve(rows.size());
        for (const QModelIndex& proxyIdx : rows) {
            const QModelIndex sourceIdx = m_proxyModel->mapToSource(proxyIdx);
            if (const auto item = m_tableModel->resultAt(sourceIdx.row()); item.has_value()) {
                selected.append(*item);
            }
        }
    }
    if (selected.isEmpty()) {
        if (const auto single = selectedSearchResult(); single.has_value()) {
            selected.append(*single);
        }
    }
    return selected;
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

void MainWindow::updateResultsEmptyState() {
    if (m_resultsViewStack == nullptr || m_emptyStatePage == nullptr) {
        return;
    }

    const int total = m_tableModel->rowCount();
    const int visible = m_proxyModel->rowCount();

    if (visible > 0) {
        m_resultsViewStack->setCurrentIndex(m_groupedViewPreferred ? kViewIndexGrouped : kViewIndexTable);
        return;
    }

    if (total > 0 && visible == 0) {
        m_emptyTitleLabel->setText(tr("All %1 result(s) hidden by active filters").arg(total));
        m_emptySubtitleLabel->setText(tr("Adjust or reset the filter bar to view matching entries."));
        m_emptyResetFilterButton->setVisible(true);
    } else if (m_context.searchOrchestrator().isSearching()) {
        m_emptyTitleLabel->setText(tr("Searching..."));
        m_emptySubtitleLabel->setText(tr("Querying selected sites for \"%1\"").arg(m_activeQuery));
        m_emptyResetFilterButton->setVisible(false);
    } else if (m_hasSearched) {
        m_emptyTitleLabel->setText(tr("No results found"));
        m_emptySubtitleLabel->setText(tr("Try broader keywords, another category, or enabling additional sites."));
        m_emptyResetFilterButton->setVisible(false);
    } else {
        m_emptyTitleLabel->setText(tr("Ready to search"));
        m_emptySubtitleLabel->setText(tr("Enter keywords or an ID (IMDb, TMDb, Bangumi, ISBN, Steam) to search."));
        m_emptyResetFilterButton->setVisible(false);
    }

    m_resultsViewStack->setCurrentIndex(kViewIndexEmpty);
}

void MainWindow::updateDetailPanelVisibility() {
    if (m_detailPanel == nullptr) {
        return;
    }
    const bool hasResults = (m_tableModel != nullptr && m_tableModel->rowCount() > 0);
    const bool shouldShow = m_detailPanelPreferred && hasResults;
    m_detailPanel->setVisible(shouldShow);
    if (shouldShow) {
        ensureDetailPanelSplitterWidth();
    }
}

void MainWindow::ensureDetailPanelSplitterWidth() {
    if (m_resultsSplitter == nullptr || m_detailPanel == nullptr || !m_detailPanel->isVisible()) {
        return;
    }
    const QList<int> sizes = m_resultsSplitter->sizes();
    const int minRight = m_detailPanel->minimumWidth();
    if (sizes.size() >= 2 && sizes.at(1) >= minRight) {
        return;
    }
    const int total = std::max({m_resultsSplitter->width(), width() - 24, 1200});
    const int rightWidth = std::clamp(total * 28 / 100, std::max(minRight, 320), 400);
    const int leftWidth = std::max(400, total - rightWidth);
    m_resultsSplitter->setSizes({leftWidth, rightWidth});
}

void MainWindow::updateViewControlsVisibility() {
    if (m_viewControlsWidget == nullptr || m_tabWidget == nullptr) {
        return;
    }
    m_viewControlsWidget->setVisible(m_tabWidget->currentIndex() == 0);
}

void MainWindow::updateIcons() {
    if (m_focusSearchAction != nullptr) {
        m_focusSearchAction->setIcon(
            QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))));
    }
    if (m_focusFilterAction != nullptr) {
        m_focusFilterAction->setIcon(
            QIcon::fromTheme(QStringLiteral("view-filter"), QIcon(QStringLiteral(":/icons/filter.svg"))));
    }
    if (m_refreshSearchAction != nullptr) {
        m_refreshSearchAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    }
    if (m_cancelSearchAction != nullptr) {
        m_cancelSearchAction->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
    }
    if (m_quitAction != nullptr) {
        m_quitAction->setIcon(QIcon::fromTheme(QStringLiteral("application-exit")));
    }
    if (m_settingsAction != nullptr) {
        m_settingsAction->setIcon(
            QIcon::fromTheme(QStringLiteral("configure"), QIcon(QStringLiteral(":/icons/settings.svg"))));
    }
    if (m_clearCacheAction != nullptr) {
        m_clearCacheAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear")));
    }
    if (m_shortcutsAction != nullptr) {
        m_shortcutsAction->setIcon(QIcon::fromTheme(QStringLiteral("configure-shortcuts")));
    }
    if (m_disclaimerAction != nullptr) {
        m_disclaimerAction->setIcon(
            QIcon::fromTheme(QStringLiteral("dialog-warning"), QIcon(QStringLiteral(":/icons/warning.svg"))));
    }
    if (m_aboutAction != nullptr) {
        m_aboutAction->setIcon(
            QIcon::fromTheme(QStringLiteral("help-about"), QIcon(QStringLiteral(":/icons/app.svg"))));
    }
    if (m_listViewButton != nullptr) {
        m_listViewButton->setIcon(QIcon::fromTheme(QStringLiteral("view-list-details"),
                                                   style()->standardIcon(QStyle::SP_FileDialogDetailedView)));
    }
    if (m_groupedViewButton != nullptr) {
        m_groupedViewButton->setIcon(
            QIcon::fromTheme(QStringLiteral("view-list-tree"), style()->standardIcon(QStyle::SP_DirIcon)));
    }
    if (m_detailPanelButton != nullptr) {
        m_detailPanelButton->setIcon(QIcon::fromTheme(
            QStringLiteral("sidebar-expand-right"),
            QIcon::fromTheme(QStringLiteral("view-right-new"), style()->standardIcon(QStyle::SP_FileDialogInfoView))));
    }
    if (m_errorBannerIcon != nullptr) {
        m_errorBannerIcon->setPixmap(
            QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning))
                .pixmap(16, 16));
    }
    if (m_errorCloseButton != nullptr) {
        m_errorCloseButton->setIcon(
            QIcon::fromTheme(QStringLiteral("window-close"), style()->standardIcon(QStyle::SP_TitleBarCloseButton)));
    }
    if (m_statusErrorButton != nullptr) {
        m_statusErrorButton->setIcon(
            QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    }
}

void MainWindow::showHeaderColumnsMenu(QHeaderView* header, const QPoint& pos) {
    if (header == nullptr || header->model() == nullptr) {
        return;
    }

    QMenu menu(this);
    const int columnCount = header->count();
    for (int col = 1; col < columnCount; ++col) {
        const QString title = header->model()->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        if (title.isEmpty()) {
            continue;
        }
        QAction* action = menu.addAction(title);
        action->setCheckable(true);
        action->setChecked(!header->isSectionHidden(col));
        connect(action, &QAction::toggled, header,
                [header, col](bool visible) { header->setSectionHidden(col, !visible); });
    }

    if (!menu.isEmpty()) {
        menu.exec(header->mapToGlobal(pos));
    }
}

void MainWindow::activateCurrentResult() {
    if (isGroupedViewEnabled()) {
        const QModelIndex idx = m_groupedTreeView->currentIndex();
        if (!idx.isValid()) {
            return;
        }
        if (m_groupedModel->isGroupIndex(idx)) {
            m_groupedTreeView->setExpanded(idx, !m_groupedTreeView->isExpanded(idx));
            return;
        }
    }

    const auto item = selectedSearchResult();
    if (!item.has_value()) {
        return;
    }
    if (!TorrentActionController::resolveMagnetUri(*item).isEmpty()) {
        m_actionController->openInClient(*item);
    } else if (!item->torrentDownloadUrl.trimmed().isEmpty()) {
        m_actionController->downloadTorrent(*item);
    } else if (!item->detailUrl.trimmed().isEmpty()) {
        m_actionController->openDetailUrl(*item);
    }
}

void MainWindow::populateItemContextMenu(QMenu& menu, const TorrentResult& item) {
    const bool canGetMagnet =
        !TorrentActionController::resolveMagnetUri(item).isEmpty() || !item.detailUrl.trimmed().isEmpty();

    QAction* copyAction = menu.addAction(
        QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))), tr("Copy Magnet"));
    copyAction->setEnabled(canGetMagnet);
    connect(copyAction, &QAction::triggered, this,
            [this, selected = item]() { m_actionController->copyMagnet(selected); });

    QAction* openClientAction =
        menu.addAction(QIcon::fromTheme(QStringLiteral("document-open-remote"),
                                        QIcon::fromTheme(QStringLiteral("internet-web-browser"),
                                                         QIcon(QStringLiteral(":/icons/external.svg")))),
                       tr("Open in BT Client"));
    openClientAction->setEnabled(canGetMagnet);
    connect(openClientAction, &QAction::triggered, this,
            [this, selected = item]() { m_actionController->openInClient(selected); });

    const QString dlLabel = item.isDirectDownload ? tr("Open Download Link") : tr("Download .torrent");
    QAction* downloadAction = menu.addAction(
        QIcon::fromTheme(QStringLiteral("download"), QIcon(QStringLiteral(":/icons/download.svg"))), dlLabel);
    downloadAction->setEnabled(!item.torrentDownloadUrl.trimmed().isEmpty() || !item.detailUrl.trimmed().isEmpty());
    connect(downloadAction, &QAction::triggered, this,
            [this, selected = item]() { m_actionController->downloadTorrent(selected); });

    QAction* openWebAction = menu.addAction(
        QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg"))),
        tr("Open Webpage"));
    openWebAction->setEnabled(!item.detailUrl.trimmed().isEmpty());
    connect(openWebAction, &QAction::triggered, this,
            [this, selected = item]() { m_actionController->openDetailUrl(selected); });

    menu.addSeparator();

    const bool fav = m_tableModel->isFavorite(item.id);
    const QIcon favIcon = fav ? QIcon::fromTheme(QStringLiteral("starred-symbolic"),
                                                 QIcon::fromTheme(QStringLiteral("rating"),
                                                                  QIcon(QStringLiteral(":/icons/star_filled.svg"))))
                              : QIcon::fromTheme(QStringLiteral("non-starred-symbolic"),
                                                 QIcon::fromTheme(QStringLiteral("bookmarks"),
                                                                  QIcon(QStringLiteral(":/icons/star.svg"))));
    QAction* favAction = menu.addAction(favIcon, fav ? tr("Remove Favorite") : tr("Add to Favorites"));
    connect(favAction, &QAction::triggered, this,
            [this, selected = item]() { m_actionController->toggleFavorite(selected); });
}

void MainWindow::showResultsContextMenu(const QPoint& pos) {
    const QModelIndex index = m_resultsTableView->indexAt(pos);
    if (index.isValid() && !m_resultsTableView->selectionModel()->isRowSelected(index.row(), QModelIndex())) {
        m_resultsTableView->selectRow(index.row());
    }

    const QList<TorrentResult> items = selectedSearchResults();
    if (items.isEmpty()) {
        return;
    }

    QMenu menu(this);
    if (items.size() > 1) {
        QAction* batchCopy =
            menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))),
                           tr("Copy Selected Magnets (%1)").arg(items.size()));
        connect(batchCopy, &QAction::triggered, this, [this, items]() { m_actionController->copyMagnetsBatch(items); });
        menu.addSeparator();
    }
    populateItemContextMenu(menu, items.first());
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
            if (!TorrentActionController::resolveMagnetUri(item).isEmpty()) {
                ++magnetCount;
            }
        }

        QAction* copyAllAction =
            menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))),
                           tr("Copy All Magnets in Group (%1)").arg(magnetCount));
        copyAllAction->setEnabled(magnetCount > 0);
        connect(copyAllAction, &QAction::triggered, this,
                [this, items, groupName = m_groupedModel->groupName(groupIdx)]() {
                    m_actionController->copyMagnetsBatch(items, groupName);
                });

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

void MainWindow::startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds) {
    m_activeQuery = rawQuery.trimmed();
    m_activeCategory = category;
    m_tabWidget->setCurrentIndex(0);
    m_context.searchOrchestrator().startSearch(m_activeQuery, category, selectedProviderIds, m_context.settings());
}

void MainWindow::openSettingsDialog(int initialTabIndex) {
    SettingsDialog dialog(m_context.settingsService(), m_context.httpClient(), &m_context.providerRegistry(), this);

    if (initialTabIndex >= 0) {
        if (auto* tabs = dialog.findChild<QTabWidget*>(); tabs != nullptr && initialTabIndex < tabs->count()) {
            tabs->setCurrentIndex(initialTabIndex);
        }
    }

    connect(&dialog, &SettingsDialog::settingsApplied, this,
            [this](const AppSettings& updated) { m_context.applySettings(updated); });
    connect(&dialog, &SettingsDialog::clearMetadataCacheRequested, this, [this]() {
        m_context.metadataResolver().clearCache();
        setStatusAnnouncement(tr("Metadata cache cleared."));
    });
    connect(&dialog, &SettingsDialog::resetDisclaimerRequested, this, [this]() {
        if (const auto res = m_context.disclaimerService().resetAcceptance(); res.has_value()) {
            m_context.disclaimerService().setActionReminderSuppressedForSession(false);
            setStatusAnnouncement(tr("Disclaimer acceptance reset."));
        } else {
            setStatusAnnouncement(res.error());
        }
    });
    connect(&dialog, &SettingsDialog::clearHistoryRequested, this, [this]() {
        if (const auto res = m_context.libraryRepository().clearHistory(); res.has_value()) {
            m_historyWidget->refresh();
            setStatusAnnouncement(tr("Search history cleared."));
        } else {
            setStatusAnnouncement(res.error());
        }
    });

    dialog.exec();
}

void MainWindow::setStatusAnnouncement(const QString& message) {
    if (m_statusMessageLabel != nullptr) {
        m_statusMessageLabel->setText(message);
        announceAccessibleStatus(m_statusMessageLabel, message);
    }
}

void MainWindow::updateStatusSummary() {
    const int total = m_tableModel->rowCount();
    const int visible = m_proxyModel->rowCount();

    const QString countText =
        (total == visible) ? tr("%1 result(s)").arg(total) : tr("%1 / %2 result(s)").arg(visible).arg(total);

    QStringList tooltips;
    int errorCount = 0;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (it->isError) {
            ++errorCount;
        }
        tooltips.append(QStringLiteral("%1: %2").arg(providerDisplayName(it.key()), it->status));
    }

    m_statusCountLabel->setVisible(total > 0 || m_hasSearched);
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

    QList<std::pair<QString, QString>> failedSites;
    QStringList tooltipLines;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (!it->isError) {
            continue;
        }
        const QString name = providerDisplayName(it.key());
        const QString detail = truncateSingleLine(it->status, 180);
        failedSites.emplace_back(name, detail);
        tooltipLines.append(QStringLiteral("%1: %2").arg(name, detail));
    }

    if (failedSites.isEmpty() || m_errorBannerDismissed) {
        m_errorBanner->setVisible(false);
        return;
    }

    QString bannerText;
    if (failedSites.size() == 1) {
        bannerText = QStringLiteral("%1: %2").arg(failedSites.first().first,
                                                  truncateSingleLine(failedSites.first().second, 100));
    } else {
        QStringList shownNames;
        const qsizetype limit = std::min<qsizetype>(2, failedSites.size());
        for (qsizetype i = 0; i < limit; ++i) {
            shownNames.append(failedSites.at(i).first);
        }
        if (failedSites.size() > limit) {
            shownNames.append(QStringLiteral("+%1").arg(failedSites.size() - limit));
        }
        bannerText = tr("%1 sites failed \u2014 %2").arg(failedSites.size()).arg(shownNames.join(QStringLiteral(", ")));
    }

    m_errorBannerLabel->setText(bannerText);
    m_errorBannerLabel->setToolTip(tooltipLines.join(QLatin1Char('\n')));
    m_errorBanner->setVisible(true);
}

void MainWindow::updateErrorBannerPalette() {
    if (m_errorBanner == nullptr || m_updatingErrorPalette) {
        return;
    }

    m_updatingErrorPalette = true;
    const QPalette appPal = QApplication::palette();
    m_errorBanner->update();

    if (m_errorDetailsButton != nullptr) {
        QPalette linkPal = appPal;
        const QColor linkColor = appPal.color(QPalette::Link);
        linkPal.setColor(QPalette::Active, QPalette::ButtonText, linkColor);
        linkPal.setColor(QPalette::Inactive, QPalette::ButtonText, linkColor);
        linkPal.setColor(QPalette::Active, QPalette::WindowText, linkColor);
        linkPal.setColor(QPalette::Inactive, QPalette::WindowText, linkColor);
        m_errorDetailsButton->setPalette(linkPal);
    }
    if (m_emptySubtitleLabel != nullptr) {
        m_emptySubtitleLabel->setForegroundRole(QPalette::PlaceholderText);
        m_emptySubtitleLabel->setPalette(appPal);
    }
    if (m_statusCountLabel != nullptr) {
        m_statusCountLabel->setForegroundRole(QPalette::PlaceholderText);
        m_statusCountLabel->setPalette(appPal);
    }

    m_updatingErrorPalette = false;
}

void MainWindow::showSiteStatusDialog() {
    QList<SiteStatusRow> rows;
    rows.reserve(m_providerStatuses.size());
    bool hasError = false;
    for (auto it = m_providerStatuses.cbegin(); it != m_providerStatuses.cend(); ++it) {
        if (it->isError) {
            hasError = true;
        }
        rows.append(SiteStatusRow{providerDisplayName(it.key()), it->status, it->isError});
    }

    SiteStatusDialog dialog(rows, hasError, this);
    connect(&dialog, &SiteStatusDialog::openSettingsRequested, this, [this]() { openSettingsDialog(0); });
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

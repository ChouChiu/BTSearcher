// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AboutDialog.h"
#include "app/AccessibilityHelper.h"
#include "app/AppContext.h"
#include "app/MainWindow.h"
#include "app/ShortcutsDialog.h"
#include "app/ThemeManager.h"
#include "app/UiStateStore.h"
#include "features/disclaimer/DisclaimerBanner.h"
#include "features/disclaimer/DisclaimerDialog.h"
#include "features/metadata/ReleaseMetadataParser.h"
#include "features/search/DetailPanelWidget.h"
#include "features/search/FilterSortBarWidget.h"
#include "features/search/SubtitleGroupTreeModel.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"
#include "features/settings/SettingsDialog.h"
#include "features/settings/SitesSettingsTab.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTreeView>
#include <QtTest/QtTest>

using namespace btsearcher;

namespace {

TorrentResult makeMockResult(const QString& id, const QString& title, const QString& providerId,
                             const QString& providerName, qint64 sizeBytes, int seeders, double rating,
                             const QString& infoHash) {
    TorrentResult r;
    r.id = id;
    r.title = title;
    r.providerId = providerId;
    r.providerName = providerName;
    r.category = Category::MoviesTV;
    r.sizeBytes = sizeBytes;
    r.seeders = seeders;
    r.leechers = 15;
    r.uploadTime = QDateTime::fromSecsSinceEpoch(1710000000LL, QTimeZone(0));
    r.rating = rating;
    r.infoHash = infoHash;
    r.magnetUri = buildMagnetUri(infoHash, title);
    ReleaseMetadataParser::enrich(r);
    return r;
}

bool detailPanelContainsText(DetailPanelWidget* panel, const QString& needle) {
    const auto labels = panel->findChildren<QLabel*>();
    for (const QLabel* label : labels) {
        if (label->text().contains(needle, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

} // namespace

class GuiSmokeTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        ThemeManager::ensureResourcesInitialized();
        AccessibilityHelper::installKeyboardFocusRing(*qApp);
    }

    void testDisclaimerDialogCheckboxGatesAccept() {
        DisclaimerDialog dialog(DisclaimerDialog::Mode::FirstLaunchAcceptance);
        QVERIFY(dialog.acceptCheckBox() != nullptr);
        QVERIFY(dialog.acceptButton() != nullptr);
        QVERIFY(dialog.textView() != nullptr);

        QVERIFY(!dialog.acceptCheckBox()->isChecked());
        QVERIFY(!dialog.acceptButton()->isEnabled());

        const QString text = dialog.textView()->toPlainText();
        QVERIFY(text.contains(QStringLiteral("24"), Qt::CaseInsensitive));
        QVERIFY(text.contains(QStringLiteral("authorized"), Qt::CaseInsensitive) ||
                text.contains(QStringLiteral("授权"), Qt::CaseInsensitive));

        dialog.acceptCheckBox()->setChecked(true);
        QVERIFY(dialog.acceptButton()->isEnabled());

        dialog.acceptCheckBox()->setChecked(false);
        QVERIFY(!dialog.acceptButton()->isEnabled());
    }

    void testMainWindowSmokeSortFilterSelectionThemeKeyboardAndA11y() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppContextOptions opts;
        opts.databasePath = QStringLiteral(":memory:");
        opts.settingsIniPath = QDir(tempDir.path()).filePath(QStringLiteral("settings.ini"));
        opts.credentialFallbackPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
        opts.forceCredentialFallback = true;

        AppContext ctx(opts);
        QVERIFY(ctx.initError().isEmpty());

        MainWindow window(ctx);
        window.show();
        QCoreApplication::processEvents();

        QVERIFY(window.disclaimerBanner() != nullptr);
        QVERIFY(!window.disclaimerBanner()->isHidden());
        QVERIFY(!window.accessibleName().isEmpty());
        QVERIFY(!window.resultsTableView()->accessibleName().isEmpty());
        QVERIFY(!window.groupedTreeView()->accessibleName().isEmpty());
        QCOMPARE(window.resultsTableView()->selectionMode(), QAbstractItemView::ExtendedSelection);
        QCOMPARE(window.tableModel()->columnCount(), 9);

        const TorrentResult r1 = makeMockResult(
            QStringLiteral("mock:1"), QStringLiteral("Inception.2010.2160p.UHD.BluRay.REMUX.DV.TrueHD.Atmos.7.1"),
            QStringLiteral("yts"), QStringLiteral("YTS"), 50LL * 1024LL * 1024LL * 1024LL, 600, 8.8,
            QStringLiteral("1111111111111111111111111111111111111111"));
        const TorrentResult r2 = makeMockResult(
            QStringLiteral("mock:2"), QStringLiteral("Interstellar.2014.1080p.BluRay.DTS-HD.MA.5.1"),
            QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"), 12LL * 1024LL * 1024LL * 1024LL, 950, 8.7,
            QStringLiteral("2222222222222222222222222222222222222222"));
        const TorrentResult r3 =
            makeMockResult(QStringLiteral("mock:3"), QStringLiteral("Unrated.Clip.720p.WEBRip.AAC.2.0"),
                           QStringLiteral("knaben"), QStringLiteral("Knaben"), 1LL * 1024LL * 1024LL * 1024LL, 25, -1.0,
                           QStringLiteral("3333333333333333333333333333333333333333"));

        window.tableModel()->appendResults({r1, r2, r3});
        QCOMPARE(window.proxyModel()->rowCount(), 3);

        window.proxyModel()->setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
        window.proxyModel()->setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
        QCOMPARE(window.proxyModel()
                     ->data(window.proxyModel()->index(0, 0), TorrentTableModel::ResultRole)
                     .value<TorrentResult>()
                     .id,
                 QStringLiteral("mock:1"));

        auto* keywordEdit = window.filterSortBar()->findChild<QLineEdit*>();
        QVERIFY(keywordEdit != nullptr);
        keywordEdit->setText(QStringLiteral("Interstellar"));
        QCoreApplication::processEvents();
        QCOMPARE(window.proxyModel()->rowCount(), 1);

        window.filterSortBar()->resetFilters();
        QCoreApplication::processEvents();
        QCOMPARE(window.proxyModel()->rowCount(), 3);

        const QModelIndex firstIdx = window.proxyModel()->index(0, 0);
        window.resultsTableView()->setCurrentIndex(firstIdx);
        window.resultsTableView()->selectRow(0);
        QCoreApplication::processEvents();
        QVERIFY(detailPanelContainsText(window.detailPanel(), QStringLiteral("Inception")));

        const TorrentResult r4 = makeMockResult(QStringLiteral("mock:4"),
                                                QStringLiteral("[LoliHouse] Frieren - 05 [WebRip 1080p HEVC-10bit]"),
                                                QStringLiteral("dmhy"), QStringLiteral("DMHY"), 700LL * 1024LL * 1024LL,
                                                180, 9.0, QStringLiteral("4444444444444444444444444444444444444444"));
        window.tableModel()->appendResults({r4});

        window.setGroupedViewEnabled(true);
        QCoreApplication::processEvents();
        QVERIFY(window.isGroupedViewEnabled());
        QVERIFY(window.groupedTreeModel()->groupCount() > 0);

        const QModelIndex firstGroupIdx = window.groupedTreeModel()->index(0, 0);
        const QModelIndex firstChildIdx = window.groupedTreeModel()->index(0, 0, firstGroupIdx);
        QVERIFY(firstChildIdx.isValid());
        window.groupedTreeView()->setCurrentIndex(firstChildIdx);
        QCoreApplication::processEvents();
        QVERIFY(detailPanelContainsText(window.detailPanel(), QStringLiteral("LoliHouse")));

        // Stress-test ElaColorAnimation QHash key immutability across repeated model resets & repaints
        QList<TorrentResult> batch;
        batch.reserve(40);
        for (int i = 0; i < 40; ++i) {
            const QString hex = QStringLiteral("%1").arg(i + 100, 40, 16, QLatin1Char('0'));
            batch.append(makeMockResult(
                QStringLiteral("stress:%1").arg(i), QStringLiteral("[Group%1] Show - %2 [1080p]").arg(i % 5).arg(i),
                QStringLiteral("dmhy"), QStringLiteral("DMHY"), 500LL * 1024LL * 1024LL, 10 + i, 8.0, hex));
        }
        window.tableModel()->appendResults(batch);
        window.groupedTreeModel()->rebuildNow();
        window.groupedTreeView()->expandAll();
        QCoreApplication::processEvents();
        (void)window.groupedTreeView()->grab();
        window.tableModel()->clear();
        window.tableModel()->appendResults(batch);
        window.groupedTreeModel()->rebuildNow();
        window.groupedTreeView()->expandAll();
        QCoreApplication::processEvents();
        (void)window.groupedTreeView()->grab();

        window.setGroupedViewEnabled(false);
        QCoreApplication::processEvents();
        QVERIFY(!window.isGroupedViewEnabled());

        window.navigateToFavorites();
        window.navigateToHistory();
        window.navigateToSearch();
        QCoreApplication::processEvents();

        window.applyTheme(QStringLiteral("light"));
        QVERIFY(qApp->styleSheet().isEmpty());
        QVERIFY(!ThemeManager::isCurrentlyDark());
        window.applyTheme(QStringLiteral("dark"));
        QVERIFY(qApp->styleSheet().isEmpty());
        QVERIFY(ThemeManager::isCurrentlyDark());

        QVERIFY(window.switchLanguage(QStringLiteral("zh_CN")));
        QCoreApplication::processEvents();
        QVERIFY(window.switchLanguage(QStringLiteral("en_US")));
        QCoreApplication::processEvents();
    }

    void testDialogsAndUiStateStore() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppContextOptions opts;
        opts.databasePath = QStringLiteral(":memory:");
        opts.settingsIniPath = QDir(tempDir.path()).filePath(QStringLiteral("settings.ini"));
        opts.credentialFallbackPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
        opts.forceCredentialFallback = true;

        AppContext ctx(opts);
        QVERIFY(ctx.initError().isEmpty());

        SettingsDialog settingsDialog(ctx.settingsService(), ctx.httpClient(), &ctx.providerRegistry());
        auto* settingsTabs = settingsDialog.findChild<QTabWidget*>();
        QVERIFY(settingsTabs != nullptr);
        QCOMPARE(settingsTabs->count(), 4);

        ShortcutsDialog shortcutsDialog;
        auto* shortcutsTable = shortcutsDialog.findChild<QTableView*>();
        QVERIFY(shortcutsTable != nullptr);
        QVERIFY(shortcutsTable->model() != nullptr);
        QVERIFY(shortcutsTable->model()->rowCount() >= 14);

        const QString uiIni = QDir(tempDir.path()).filePath(QStringLiteral("ui_state.ini"));
        UiStateStore store(uiIni);
        UiStateSnapshot snap;
        snap.filterBarExpanded = false;
        snap.groupedViewEnabled = true;
        snap.tableColumnWidths = {300, 100, 80};
        store.save(snap);
        const UiStateSnapshot restored = store.load();
        QCOMPARE(restored.filterBarExpanded, false);
        QCOMPARE(restored.groupedViewEnabled, true);
        QCOMPARE(restored.tableColumnWidths, QList<int>({300, 100, 80}));

        AboutDialog aboutDialog;
        QVERIFY(aboutDialog.tabWidget() != nullptr);
        QCOMPARE(aboutDialog.tabWidget()->count(), 3);
        QVERIFY(aboutDialog.disclaimerTextView()->toPlainText().contains(QStringLiteral("24")));
        QVERIFY(
            aboutDialog.licenseTextView()->toPlainText().contains(QStringLiteral("AGPL"), Qt::CaseInsensitive) ||
            aboutDialog.licenseTextView()->toPlainText().contains(QStringLiteral("GNU AFFERO"), Qt::CaseInsensitive));
    }

    void testCtrlCZeroConflictAndKeyboardActions() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppContextOptions opts;
        opts.databasePath = QStringLiteral(":memory:");
        opts.settingsIniPath = QDir(tempDir.path()).filePath(QStringLiteral("settings.ini"));
        opts.credentialFallbackPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
        opts.forceCredentialFallback = true;

        AppContext ctx(opts);
        QVERIFY(ctx.initError().isEmpty());
        ctx.disclaimerService().setActionReminderSuppressedForSession(true);

        const TorrentResult item =
            makeMockResult(QStringLiteral("ctrlc:1"), QStringLiteral("CtrlC.Test.Movie.2025.1080p.BluRay"),
                           QStringLiteral("yts"), QStringLiteral("YTS"), 2LL * 1024LL * 1024LL * 1024LL, 120, 8.4,
                           QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
        QVERIFY(ctx.libraryRepository().addFavorite(item).has_value());

        MainWindow window(ctx);
        window.show();
        QCoreApplication::processEvents();

        // Verify MainWindow has NO WindowShortcut Ctrl+C that could conflict with text edits or FavoritesWidget.
        const auto shortcuts = window.findChildren<QShortcut*>();
        for (const QShortcut* sc : shortcuts) {
            if (sc->key() == QKeySequence(QStringLiteral("Ctrl+C"))) {
                QVERIFY(sc->context() != Qt::WindowShortcut);
            }
        }

        // 1. Ctrl+C in search input copies selected text, NOT magnet URI.
        auto* queryEdit = window.searchBar()->findChild<QLineEdit*>();
        QVERIFY(queryEdit != nullptr);
        queryEdit->setText(QStringLiteral("copy-this-query"));
        queryEdit->selectAll();
        queryEdit->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(queryEdit, Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("copy-this-query"));

        // 2. Ctrl+C on results table emits copyMagnetRequested without ambiguity.
        window.tableModel()->appendResults({item});
        window.resultsTableView()->selectRow(0);
        window.resultsTableView()->setCurrentIndex(window.proxyModel()->index(0, 0));
        window.resultsTableView()->setFocus();
        QCoreApplication::processEvents();
        QSignalSpy workspaceCopySpy(window.searchWorkspace(), &SearchWorkspaceWidget::copyMagnetRequested);
        QTest::keyClick(window.resultsTableView(), Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(workspaceCopySpy.count(), 1);
        QVERIFY(QApplication::clipboard()->text().contains(item.infoHash, Qt::CaseInsensitive));

        // 3. Ctrl+C on FavoritesWidget table emits copyMagnetRequested without ShortcutAmbiguous.
        window.navigateToFavorites();
        window.favoritesWidget()->refresh();
        QCoreApplication::processEvents();
        auto* favTable = window.favoritesWidget()->findChild<QTableWidget*>();
        QVERIFY(favTable != nullptr);
        QCOMPARE(favTable->rowCount(), 1);
        favTable->selectRow(0);
        favTable->setCurrentCell(0, 0);
        favTable->setFocus();
        QCoreApplication::processEvents();
        QSignalSpy favCopySpy(window.favoritesWidget(), &FavoritesWidget::copyMagnetRequested);
        QTest::keyClick(favTable, Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(favCopySpy.count(), 1);
    }

    void testSitesTabSpaceToggleAndSettingsLiveRetranslation() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppContextOptions opts;
        opts.databasePath = QStringLiteral(":memory:");
        opts.settingsIniPath = QDir(tempDir.path()).filePath(QStringLiteral("settings.ini"));
        opts.credentialFallbackPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
        opts.forceCredentialFallback = true;

        AppContext ctx(opts);
        QVERIFY(ctx.initError().isEmpty());

        SiteConfig torznab;
        torznab.id = QStringLiteral("torznab_test1");
        torznab.displayName = QStringLiteral("Local Jackett");
        torznab.baseUrl = QStringLiteral("http://127.0.0.1:9117/api");
        torznab.defaultBaseUrl = torznab.baseUrl;
        torznab.enabled = true;
        torznab.isTorznab = true;

        SitesSettingsTab sitesTab(ctx.httpClient(), &ctx.providerRegistry(), []() { return 10000; });
        sitesTab.loadSites(ctx.settings().sites, {torznab});
        sitesTab.show();
        QCoreApplication::processEvents();

        const auto tables = sitesTab.findChildren<QTableWidget*>();
        QCOMPARE(tables.size(), 2);
        QTableWidget* builtInTable = tables.at(0);
        QTableWidget* torznabTable = tables.at(1);
        QVERIFY(builtInTable->rowCount() > 0);
        QCOMPARE(torznabTable->rowCount(), 1);

        // AccessibleTextRole assertions on SitesSettingsTab tables.
        QVERIFY(!builtInTable->item(0, 0)->data(Qt::AccessibleTextRole).toString().isEmpty());
        QVERIFY(!builtInTable->item(0, 3)->data(Qt::AccessibleTextRole).toString().isEmpty());
        QVERIFY(!builtInTable->item(0, 5)->data(Qt::AccessibleTextRole).toString().isEmpty());
        QVERIFY(!torznabTable->item(0, 0)->data(Qt::AccessibleTextRole).toString().isEmpty());

        // Keyboard Space on m_torznabTable toggles enabled and syncs to collectTorznabSites().
        torznabTable->setCurrentCell(0, 0);
        torznabTable->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(torznabTable, Qt::Key_Space);
        QCoreApplication::processEvents();
        QCOMPARE(torznabTable->item(0, 0)->checkState(), Qt::Unchecked);
        QCOMPARE(sitesTab.collectTorznabSites().first().enabled, false);

        QTest::keyClick(torznabTable, Qt::Key_Space);
        QCoreApplication::processEvents();
        QCOMPARE(torznabTable->item(0, 0)->checkState(), Qt::Checked);
        QCOMPARE(sitesTab.collectTorznabSites().first().enabled, true);

        // Live LanguageChange retranslation on open SettingsDialog.
        MainWindow window(ctx);
        QVERIFY(window.switchLanguage(QStringLiteral("en_US")));
        SettingsDialog settingsDialog(ctx.settingsService(), ctx.httpClient(), &ctx.providerRegistry(), &window);
        settingsDialog.show();
        QCoreApplication::processEvents();

        const QString englishTitle = settingsDialog.windowTitle();
        QCOMPARE(englishTitle, QStringLiteral("Settings"));

        QVERIFY(window.switchLanguage(QStringLiteral("zh_CN")));
        QCoreApplication::processEvents();
        QVERIFY(settingsDialog.windowTitle() != englishTitle);

        QVERIFY(window.switchLanguage(QStringLiteral("en_US")));
        QCoreApplication::processEvents();
        QCOMPARE(settingsDialog.windowTitle(), QStringLiteral("Settings"));
    }

    void testWcagContrastAndMinWidthLayoutGeometry() {
        // WCAG AA (>= 4.5:1) normal text & WCAG 1.4.11 (>= 3.0:1) UI borders across Light & Dark themes.
        const QColor lightBg(0xfb, 0xfb, 0xfb);
        const QColor lightSelected(0xf2, 0xf2, 0xf2);
        const QColor darkBg(0x2b, 0x2b, 0x2b);
        const QColor darkSelected(0x37, 0x37, 0x37);

        QVERIFY2(contrastRatio(mutedTableTextColor(false), lightBg) >= 4.5, "Light muted text must meet WCAG AA");
        QVERIFY2(contrastRatio(mutedTableTextColor(false), lightSelected) >= 4.5,
                 "Light muted text on selected row must meet WCAG AA");
        QVERIFY2(contrastRatio(mutedTableTextColor(true), darkBg) >= 4.5, "Dark muted text must meet WCAG AA");
        QVERIFY2(contrastRatio(mutedTableTextColor(true), darkSelected) >= 4.5,
                 "Dark muted text on selected row must meet WCAG AA");

        QVERIFY2(contrastRatio(ratingAccentColor(false), lightSelected) >= 4.5, "Light rating color must meet WCAG AA");
        QVERIFY2(contrastRatio(ratingAccentColor(true), darkSelected) >= 4.5, "Dark rating color must meet WCAG AA");

        for (const int seeders : {0, 5, 50}) {
            QVERIFY2(contrastRatio(seederStatusColor(seeders, false), lightSelected) >= 4.5,
                     "Light seeder color must meet WCAG AA");
            QVERIFY2(contrastRatio(seederStatusColor(seeders, true), darkSelected) >= 4.5,
                     "Dark seeder color must meet WCAG AA");
        }

        const auto checkPill = [](const PillColors& pill, const QColor& surface) {
            const QColor resolvedBg = blendColors(surface, pill.background, pill.background.alphaF());
            return contrastRatio(pill.foreground, resolvedBg);
        };
        QVERIFY2(checkPill(video4kPillColors(false), lightSelected) >= 4.5, "Light 4K pill must meet WCAG AA");
        QVERIFY2(checkPill(video4kPillColors(true), darkSelected) >= 4.5, "Dark 4K pill must meet WCAG AA");
        QVERIFY2(checkPill(video1080pPillColors(false), lightSelected) >= 4.5, "Light 1080p pill must meet WCAG AA");
        QVERIFY2(checkPill(video1080pPillColors(true), darkSelected) >= 4.5, "Dark 1080p pill must meet WCAG AA");
        QVERIFY2(checkPill(audioHighResPillColors(false), lightSelected) >= 4.5, "Light audio pill must meet WCAG AA");
        QVERIFY2(checkPill(audioHighResPillColors(true), darkSelected) >= 4.5, "Dark audio pill must meet WCAG AA");

        QVERIFY2(contrastRatio(accessibleBorderColor(false), QColor(0xf3, 0xf3, 0xf3)) >= 3.0,
                 "Light border must meet WCAG 1.4.11");
        QVERIFY2(contrastRatio(accessibleBorderColor(true), QColor(0x20, 0x20, 0x20)) >= 3.0,
                 "Dark border must meet WCAG 1.4.11");

        // 1020px min-width layout geometry checks.
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        AppContextOptions opts;
        opts.databasePath = QStringLiteral(":memory:");
        opts.settingsIniPath = QDir(tempDir.path()).filePath(QStringLiteral("settings.ini"));
        opts.credentialFallbackPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
        opts.forceCredentialFallback = true;

        AppContext ctx(opts);
        QVERIFY(ctx.initError().isEmpty());
        const TorrentResult fav =
            makeMockResult(QStringLiteral("geo:1"), QStringLiteral("Geometry.Check.Movie.2025.2160p.REMUX"),
                           QStringLiteral("yts"), QStringLiteral("YTS"), 10LL * 1024LL * 1024LL * 1024LL, 200, 8.9,
                           QStringLiteral("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"));
        QVERIFY(ctx.libraryRepository().addFavorite(fav).has_value());

        MainWindow window(ctx);
        window.resize(1020, 680);
        window.show();
        QCoreApplication::processEvents();

        // Expanded filter panel must sit full-width below the toolbar and fit cleanly inside workspace width.
        window.filterSortBar()->setExpanded(true);
        QCoreApplication::processEvents();
        QWidget* filterPanel = window.filterSortBar()->filterPanel();
        QVERIFY(filterPanel != nullptr);
        QVERIFY(filterPanel->isVisible());
        QVERIFY2(filterPanel->width() <= window.searchWorkspace()->width(),
                 "Expanded filter panel must fit cleanly within 1020px workspace width");
        QVERIFY2(filterPanel->minimumSizeHint().width() <= window.searchWorkspace()->width(),
                 "Expanded filter panel min width must not overflow workspace at 1020px");

        // Favorites ColTitle must have >= 200px width at 1020px window width.
        window.navigateToFavorites();
        window.favoritesWidget()->refresh();
        auto* favTable = window.favoritesWidget()->findChild<QTableWidget*>();
        QVERIFY(favTable != nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(favTable->isVisible() && favTable->width() >= 600, 1500);
        QCoreApplication::processEvents();
        QVERIFY2(favTable->columnWidth(0) >= 200,
                 qPrintable(QStringLiteral("Favorites ColTitle width was %1px (table width %2px, < 200px)")
                                .arg(favTable->columnWidth(0))
                                .arg(favTable->width())));
    }
};

QTEST_MAIN(GuiSmokeTest)
#include "test_gui_smoke.moc"

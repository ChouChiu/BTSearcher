// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AboutDialog.h"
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

#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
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
    r.uploadTime = QDateTime::fromSecsSinceEpoch(1710000000LL, QTimeZone::utc());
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

    void testMainWindowSmokeSortFilterSelectionThemeAndI18n() {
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

        // Disclaimer banner must be present and visible.
        QVERIFY(window.disclaimerBanner() != nullptr);
        QVERIFY(!window.disclaimerBanner()->isHidden());

        // Inject mock TorrentResults and verify 9 columns.
        QVERIFY(window.tableModel() != nullptr);
        QVERIFY(window.proxyModel() != nullptr);
        QVERIFY(window.resultsTableView() != nullptr);
        QVERIFY(window.detailPanel() != nullptr);
        QVERIFY(window.filterSortBar() != nullptr);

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
                           QStringLiteral("1337x"), QStringLiteral("1337x"), 1LL * 1024LL * 1024LL * 1024LL, 25, -1.0,
                           QStringLiteral("3333333333333333333333333333333333333333"));

        window.tableModel()->appendResults({r1, r2, r3});
        QCOMPARE(window.tableModel()->rowCount(), 3);
        QCOMPARE(window.proxyModel()->rowCount(), 3);

        // Primary + secondary sort verification
        window.proxyModel()->setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
        window.proxyModel()->setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
        QCOMPARE(window.proxyModel()
                     ->data(window.proxyModel()->index(0, 0), TorrentTableModel::ResultRole)
                     .value<TorrentResult>()
                     .id,
                 QStringLiteral("mock:1"));

        // Filter via FilterSortBarWidget keyword input
        auto* keywordEdit = window.filterSortBar()->findChild<QLineEdit*>();
        QVERIFY(keywordEdit != nullptr);
        keywordEdit->setText(QStringLiteral("Interstellar"));
        QCoreApplication::processEvents();
        QCOMPARE(window.proxyModel()->rowCount(), 1);
        QCOMPARE(window.proxyModel()
                     ->data(window.proxyModel()->index(0, 0), TorrentTableModel::ResultRole)
                     .value<TorrentResult>()
                     .id,
                 QStringLiteral("mock:2"));

        // Reset filter via FilterSortBarWidget
        window.filterSortBar()->resetFilters();
        QCoreApplication::processEvents();
        QCOMPARE(window.proxyModel()->rowCount(), 3);

        // Select first row and verify DetailPanelWidget updates
        const QModelIndex firstIdx = window.proxyModel()->index(0, 0);
        window.resultsTableView()->setCurrentIndex(firstIdx);
        window.resultsTableView()->selectRow(0);
        QCoreApplication::processEvents();
        QVERIFY(detailPanelContainsText(window.detailPanel(), QStringLiteral("Inception")));

        // Append a fansub release and test By Group tree view toggle & selection
        const TorrentResult r4 = makeMockResult(QStringLiteral("mock:4"),
                                                QStringLiteral("[LoliHouse] Frieren - 05 [WebRip 1080p HEVC-10bit]"),
                                                QStringLiteral("dmhy"), QStringLiteral("DMHY"), 700LL * 1024LL * 1024LL,
                                                180, 9.0, QStringLiteral("4444444444444444444444444444444444444444"));
        window.tableModel()->appendResults({r4});

        QVERIFY(window.groupedTreeView() != nullptr);
        QVERIFY(window.groupedTreeModel() != nullptr);
        QVERIFY(!window.isGroupedViewEnabled());

        window.setGroupedViewEnabled(true);
        QCoreApplication::processEvents();
        QVERIFY(window.isGroupedViewEnabled());
        QVERIFY(window.groupedTreeModel()->groupCount() > 0);

        const QModelIndex firstGroupIdx = window.groupedTreeModel()->index(0, 0);
        QVERIFY(window.groupedTreeModel()->isGroupIndex(firstGroupIdx));
        const QModelIndex firstChildIdx = window.groupedTreeModel()->index(0, 0, firstGroupIdx);
        QVERIFY(firstChildIdx.isValid());
        window.groupedTreeView()->setCurrentIndex(firstChildIdx);
        QCoreApplication::processEvents();
        QVERIFY(detailPanelContainsText(window.detailPanel(), QStringLiteral("LoliHouse")));
        QVERIFY(detailPanelContainsText(window.detailPanel(), QStringLiteral("EP05")));

        window.setGroupedViewEnabled(false);
        QCoreApplication::processEvents();
        QVERIFY(!window.isGroupedViewEnabled());

        // Toggle Light and Dark themes cleanly without installing a global QStyleSheetStyle wrapper
        window.applyTheme(QStringLiteral("light"));
        QVERIFY(qApp->styleSheet().isEmpty());
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() >= 128);
        window.applyTheme(QStringLiteral("dark"));
        QVERIFY(qApp->styleSheet().isEmpty());
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 128);

        // Switch languages zh_CN <-> en_US cleanly
        QVERIFY(window.switchLanguage(QStringLiteral("zh_CN")));
        QCoreApplication::processEvents();
        QVERIFY(window.switchLanguage(QStringLiteral("en_US")));
        QCoreApplication::processEvents();
    }

    void testSettingsDialogAndAboutDialogInstantiate() {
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
        QVERIFY(settingsDialog.findChild<QTabWidget*>() != nullptr);
        QVERIFY(settingsDialog.findChild<QTabWidget*>()->count() >= 4);

        // Verify Sukebei Nyaa (NSFW) is disabled by default
        bool foundSukebei = false;
        for (const SiteConfig& site : ctx.settings().sites) {
            if (site.id == QLatin1String("sukebei")) {
                foundSukebei = true;
                QVERIFY(site.isNsfw);
                QVERIFY(!site.enabled);
            }
        }
        QVERIFY(foundSukebei);

        // Verify ShortcutsDialog instantiates with entries
        ShortcutsDialog shortcutsDialog;
        auto* shortcutsTable = shortcutsDialog.findChild<QTableWidget*>();
        QVERIFY(shortcutsTable != nullptr);
        QVERIFY(shortcutsTable->rowCount() >= 10);

        // Verify UiStateStore round-trip persistence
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

        // Verify MainWindow accessibility names & ExtendedSelection
        MainWindow window(ctx);
        QVERIFY(!window.accessibleName().isEmpty());
        QVERIFY(!window.resultsTableView()->accessibleName().isEmpty());
        QCOMPARE(window.resultsTableView()->selectionMode(), QAbstractItemView::ExtendedSelection);

        AboutDialog aboutDialog;
        QVERIFY(aboutDialog.tabWidget() != nullptr);
        QVERIFY(aboutDialog.tabWidget()->count() >= 3);

        QVERIFY(aboutDialog.disclaimerTextView() != nullptr);
        const QString disclaimerText = aboutDialog.disclaimerTextView()->toPlainText();
        QVERIFY(disclaimerText.contains(QStringLiteral("24"), Qt::CaseInsensitive));

        QVERIFY(aboutDialog.licenseTextView() != nullptr);
        const QString licenseText = aboutDialog.licenseTextView()->toPlainText();
        QVERIFY(licenseText.contains(QStringLiteral("GNU AFFERO GENERAL PUBLIC LICENSE"), Qt::CaseInsensitive) ||
                licenseText.contains(QStringLiteral("AGPL"), Qt::CaseInsensitive));
    }
};

QTEST_MAIN(GuiSmokeTest)
#include "test_gui_smoke.moc"

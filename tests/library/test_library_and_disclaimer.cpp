// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerService.h"
#include "features/library/LibraryRepository.h"
#include "features/settings/SettingsService.h"
#include "shared/security/CredentialStore.h"
#include "shared/storage/AppDatabase.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>

#include <gtest/gtest.h>

using namespace btsearcher;

TEST(LibraryRepositoryTest, HistoryAndFavoritesCrudRoundtrip) {
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());

    LibraryRepository repo(db);

    const auto h1 = repo.addHistory(QStringLiteral("interstellar"), Category::Movies, QStringLiteral("tt0816692"), 24);
    ASSERT_TRUE(h1.has_value()) << h1.error().toStdString();
    const auto h2 = repo.addHistory(QStringLiteral("rust book"), Category::Books, QStringLiteral("9781718503106"), 8);
    ASSERT_TRUE(h2.has_value()) << h2.error().toStdString();

    auto history = repo.listHistory(10);
    ASSERT_EQ(history.size(), 2);

    ASSERT_TRUE(repo.removeHistory(*h1).has_value());
    history = repo.listHistory(10);
    ASSERT_EQ(history.size(), 1);
    EXPECT_EQ(history.first().rawQuery, QStringLiteral("rust book"));

    ASSERT_TRUE(repo.clearHistory().has_value());
    EXPECT_TRUE(repo.listHistory(10).isEmpty());

    TorrentResult item;
    item.id = QStringLiteral("yts:4242:aaa");
    item.providerId = QStringLiteral("yts");
    item.providerName = QStringLiteral("YTS");
    item.title = QStringLiteral("Interstellar (2014) [2160p BluRay]");
    item.category = Category::Movies;
    item.sizeBytes = 6979321856LL;
    item.seeders = 540;
    item.rating = 8.7;
    item.imdbId = QStringLiteral("tt0816692");
    item.magnetUri = QStringLiteral("magnet:?xt=urn:btih:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");

    EXPECT_FALSE(repo.isFavorite(item.id));
    ASSERT_TRUE(repo.addFavorite(item, QStringLiteral("Watch this weekend")).has_value());
    EXPECT_TRUE(repo.isFavorite(item.id));

    auto favs = repo.listFavorites();
    ASSERT_EQ(favs.size(), 1);
    EXPECT_EQ(favs.first().favoriteNote, QStringLiteral("Watch this weekend"));
    EXPECT_DOUBLE_EQ(favs.first().rating, 8.7);

    ASSERT_TRUE(repo.updateFavoriteNote(item.id, QStringLiteral("Updated note")).has_value());
    EXPECT_EQ(repo.listFavorites().first().favoriteNote, QStringLiteral("Updated note"));
    EXPECT_TRUE(repo.favoriteIds().contains(item.id));

    ASSERT_TRUE(repo.removeFavorite(item.id).has_value());
    EXPECT_FALSE(repo.isFavorite(item.id));
    EXPECT_TRUE(repo.listFavorites().isEmpty());
}

TEST(DisclaimerServiceTest, AcceptanceStateSessionSuppressionAndLegalText) {
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());

    DisclaimerService service(db);
    EXPECT_FALSE(service.isAccepted());
    EXPECT_FALSE(service.acceptedAt().isValid());

    ASSERT_TRUE(service.recordAcceptance().has_value());
    EXPECT_TRUE(service.isAccepted());
    EXPECT_TRUE(service.acceptedAt().isValid());

    service.setActionReminderSuppressedForSession(true);
    EXPECT_TRUE(service.isActionReminderSuppressedForSession());

    ASSERT_TRUE(service.resetAcceptance().has_value());
    EXPECT_FALSE(service.isAccepted());
    EXPECT_FALSE(service.isActionReminderSuppressedForSession());

    const QString fullText = DisclaimerService::fullDisclaimerText();
    EXPECT_TRUE(fullText.contains(QStringLiteral("24 hours"), Qt::CaseInsensitive));
    EXPECT_TRUE(fullText.contains(QStringLiteral("authorized"), Qt::CaseInsensitive));

    const QString bannerText = DisclaimerService::shortBannerText();
    EXPECT_TRUE(bannerText.contains(QStringLiteral("24 hours"), Qt::CaseInsensitive));
    EXPECT_TRUE(bannerText.contains(QStringLiteral("authorized"), Qt::CaseInsensitive));
}

TEST(SettingsServiceTest, DefaultFortyNineSitesAndLoadSaveRoundtrip) {
    const QList<SiteConfig> defaults = SettingsService::defaultSiteConfigs();
    EXPECT_EQ(defaults.size(), 49);

    bool foundSukebei = false;
    bool foundBitSearch = false;
    bool foundMetalTracker = false;
    bool foundTokyoTosho = false;
    bool foundDodi = false;
    for (const SiteConfig& site : defaults) {
        if (site.id == QLatin1String("sukebei")) {
            foundSukebei = true;
            EXPECT_TRUE(site.isNsfw);
            EXPECT_FALSE(site.enabled);
        }
        if (site.id == QLatin1String("bitsearch")) {
            foundBitSearch = true;
        }
        if (site.id == QLatin1String("metaltracker")) {
            foundMetalTracker = true;
        }
        if (site.id == QLatin1String("tokyotosho")) {
            foundTokyoTosho = true;
        }
        if (site.id == QLatin1String("dodi")) {
            foundDodi = true;
        }
    }
    EXPECT_TRUE(foundSukebei);
    EXPECT_FALSE(foundBitSearch);
    EXPECT_FALSE(foundMetalTracker);
    EXPECT_FALSE(foundTokyoTosho);
    EXPECT_TRUE(foundDodi);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString iniPath = QDir(tempDir.path()).filePath(QStringLiteral("btsearcher.ini"));
    const QString secretsPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));

    // Seed legacy URLs and removed sites to verify automatic migration & pruning on load()
    {
        QSettings legacyIni(iniPath, QSettings::IniFormat);
        legacyIni.setValue(QStringLiteral("sites/limetorrents/baseUrl"),
                           QStringLiteral("https://www.limetorrents.lol"));
        legacyIni.setValue(QStringLiteral("sites/solidtorrents/baseUrl"), QStringLiteral("https://solidtorrents.to"));
        legacyIni.setValue(QStringLiteral("sites/seadex/baseUrl"), QStringLiteral("https://releases.moe"));
        legacyIni.setValue(QStringLiteral("sites/metaltracker/baseUrl"),
                           QStringLiteral("https://en.metal-tracker.com"));
        legacyIni.setValue(QStringLiteral("sites/metaltracker/enabled"), true);
        legacyIni.setValue(QStringLiteral("sites/dodi/baseUrl"), QStringLiteral("https://dodi-repacks.site"));
        legacyIni.setValue(QStringLiteral("sites/dodi/enabled"), true);
        legacyIni.sync();
    }

    CredentialStore creds(QStringLiteral("io.github.btsearcher.test.settings"));
    creds.setFallbackPath(secretsPath);
    creds.setForceFallback(true);

    SettingsService svc(creds, iniPath);
    AppSettings settings = svc.current();
    EXPECT_EQ(settings.sites.size(), 49);

    for (const SiteConfig& site : settings.sites) {
        if (site.id == QLatin1String("limetorrents")) {
            EXPECT_EQ(site.baseUrl, QStringLiteral("https://www.limetorrents.fun"));
        } else if (site.id == QLatin1String("solidtorrents")) {
            EXPECT_EQ(site.baseUrl, QStringLiteral("https://bitsearch.eu"));
        } else if (site.id == QLatin1String("seadex")) {
            EXPECT_EQ(site.baseUrl, QStringLiteral("https://seadex.moe"));
        }
    }

    {
        QSettings migratedIni(iniPath, QSettings::IniFormat);
        migratedIni.beginGroup(QStringLiteral("sites"));
        const QStringList groups = migratedIni.childGroups();
        EXPECT_FALSE(groups.contains(QStringLiteral("metaltracker")));
        migratedIni.endGroup();
    }

    settings.language = QStringLiteral("en_US");
    settings.theme = QStringLiteral("dark");
    settings.maxResultsPerProvider = 75;
    settings.requestTimeoutMs = 20000;
    settings.tmdbApiKey = QStringLiteral("tmdb-secret-key");
    settings.omdbApiKey = QStringLiteral("omdb-secret-key");
    settings.proxy.enabled = true;
    settings.proxy.type = ProxyType::Socks5;
    settings.proxy.host = QStringLiteral("127.0.0.1");
    settings.proxy.port = 1080;
    settings.proxy.username = QStringLiteral("proxyuser");
    settings.proxy.password = QStringLiteral("proxypass");

    SiteConfig torznab;
    torznab.id = QStringLiteral("torznab_1");
    torznab.displayName = QStringLiteral("Prowlarr");
    torznab.baseUrl = QStringLiteral("http://localhost:9696/1/api");
    torznab.apiKey = QStringLiteral("torznab-api-key");
    torznab.isTorznab = true;
    settings.torznabSites.append(torznab);

    svc.save(settings);

    SettingsService reloadedSvc(creds, iniPath);
    const AppSettings loaded = reloadedSvc.current();

    EXPECT_EQ(loaded.language, QStringLiteral("en_US"));
    EXPECT_EQ(loaded.theme, QStringLiteral("dark"));
    EXPECT_EQ(loaded.maxResultsPerProvider, 75);
    EXPECT_EQ(loaded.requestTimeoutMs, 20000);

    HttpClient http;
    reloadedSvc.applyProxy(http);
    EXPECT_EQ(http.defaultTimeoutMs(), 20000);
    EXPECT_EQ(loaded.tmdbApiKey, QStringLiteral("tmdb-secret-key"));
    EXPECT_EQ(loaded.omdbApiKey, QStringLiteral("omdb-secret-key"));
    EXPECT_TRUE(loaded.proxy.enabled);
    EXPECT_EQ(loaded.proxy.type, ProxyType::Socks5);
    EXPECT_EQ(loaded.proxy.password, QStringLiteral("proxypass"));
    ASSERT_EQ(loaded.torznabSites.size(), 1);
    EXPECT_EQ(loaded.torznabSites.first().apiKey, QStringLiteral("torznab-api-key"));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

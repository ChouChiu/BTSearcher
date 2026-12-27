// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/AuthService.h"
#include "features/providers/ProviderRegistry.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/books/AnnasArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/games/FitGirlProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/rutracker/RuTrackerProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/x1337/Provider1337x.h"
#include "features/providers/yts/YtsProvider.h"
#include "shared/encoding/Cp1251Codec.h"

#include <QCoreApplication>

#include <gtest/gtest.h>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

// 1. RuTracker (CP1251 search, auth redirect, captcha, logged-in detection, topic magnet)
TEST(ProvidersOfflineTest, RuTrackerParsesCp1251SearchAndTopicMagnet) {
    const QByteArray rawSearch = loadFixtureBytes(QStringLiteral("rutracker_search_cp1251.html"));
    const auto parsed = RuTrackerProvider::parseSearchHtml(rawSearch, QStringLiteral("https://rutracker.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& first = parsed->at(0);
    EXPECT_EQ(first.id, QStringLiteral("rutracker:6123456"));
    EXPECT_EQ(first.providerId, QStringLiteral("rutracker"));
    EXPECT_TRUE(first.title.contains(QStringLiteral("Интерстеллар")));
    EXPECT_EQ(first.category, Category::MoviesTV);
    EXPECT_EQ(first.sizeBytes, 52613349376LL);
    EXPECT_EQ(first.seeders, 785);
    EXPECT_EQ(first.leechers, 43);
    EXPECT_EQ(first.uploadTime.toSecsSinceEpoch(), 1710500000LL);
    EXPECT_EQ(first.torrentDownloadUrl, QStringLiteral("https://rutracker.org/forum/dl.php?t=6123456"));
    EXPECT_TRUE(first.requiresAuthForDownload);
    EXPECT_GT(first.videoQualityScore, 4000);
    EXPECT_GT(first.audioQualityScore, 5000);

    const TorrentResult& second = parsed->at(1);
    EXPECT_EQ(second.category, Category::Anime);
    EXPECT_EQ(second.sizeBytes, 13421772800LL); // 12,5 ГБ
    EXPECT_EQ(second.seeders, 312);

    const QString decodedSearch = Cp1251Codec::decode(rawSearch);
    EXPECT_TRUE(AuthService::detectRuTrackerLoggedIn(decodedSearch));

    // Login + CAPTCHA fixture
    const QByteArray rawLogin = loadFixtureBytes(QStringLiteral("rutracker_login_captcha_cp1251.html"));
    const auto authErr = RuTrackerProvider::parseSearchHtml(rawLogin, QStringLiteral("https://rutracker.org"));
    EXPECT_FALSE(authErr.has_value());
    EXPECT_TRUE(authErr.error().contains(QStringLiteral("authentication"), Qt::CaseInsensitive));

    const QString decodedLogin = Cp1251Codec::decode(rawLogin);
    EXPECT_FALSE(AuthService::detectRuTrackerLoggedIn(decodedLogin));
    const auto captcha = AuthService::detectRuTrackerCaptcha(decodedLogin, QStringLiteral("https://rutracker.org"));
    ASSERT_TRUE(captcha.has_value());
    EXPECT_EQ(captcha->capSid, QStringLiteral("9a8b7c6d5e4f"));
    EXPECT_EQ(captcha->capCodeField, QStringLiteral("cap_code_abc123"));
    EXPECT_EQ(captcha->imageUrl.toString(), QStringLiteral("https://static.rutracker.cc/captcha/9a8b7c6d5e4f.jpg"));

    // Topic magnet fixture
    const QByteArray rawTopic = loadFixtureBytes(QStringLiteral("rutracker_topic_magnet_cp1251.html"));
    const QString magnet = RuTrackerProvider::parseTopicMagnetHtml(rawTopic);
    EXPECT_TRUE(magnet.startsWith(QStringLiteral("magnet:?xt=urn:btih:DEADBEEF")));
}

// 2. The Pirate Bay
TEST(ProvidersOfflineTest, PirateBayParsesResultsAndEmptySentinel) {
    const auto parsed = PirateBayProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("piratebay_search.json")),
                                                           QStringLiteral("https://apibay.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& first = parsed->at(0);
    EXPECT_EQ(first.providerId, QStringLiteral("piratebay"));
    EXPECT_EQ(first.category, Category::MoviesTV);
    EXPECT_EQ(first.sizeBytes, 68719476736LL);
    EXPECT_EQ(first.seeders, 315);
    EXPECT_EQ(first.leechers, 42);
    EXPECT_EQ(first.imdbId, QStringLiteral("tt1375666"));
    EXPECT_TRUE(first.magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:0123456789abcdef")));
    EXPECT_GT(first.videoQualityScore, 4400);
    EXPECT_GT(first.audioQualityScore, 5000);

    const TorrentResult& second = parsed->at(1);
    EXPECT_EQ(second.category, Category::Books);
    EXPECT_TRUE(second.version.contains(QStringLiteral("v6.8")));

    const auto empty = PirateBayProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("piratebay_empty.json")),
                                                          QStringLiteral("https://apibay.org"));
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->isEmpty());
}

// 3. YTS
TEST(ProvidersOfflineTest, YtsParsesMultipleTorrentsPerMovieWithRatingAndImdb) {
    const auto parsed = YtsProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("yts_movies.json")),
                                                     QStringLiteral("https://yts.mx"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& uhd = parsed->at(0);
    EXPECT_EQ(uhd.providerId, QStringLiteral("yts"));
    EXPECT_EQ(uhd.category, Category::MoviesTV);
    EXPECT_EQ(uhd.imdbId, QStringLiteral("tt0816692"));
    EXPECT_DOUBLE_EQ(uhd.rating, 8.7);
    EXPECT_EQ(uhd.seeders, 540);
    EXPECT_EQ(uhd.leechers, 72);
    EXPECT_EQ(uhd.sizeBytes, 6979321856LL);
    EXPECT_TRUE(uhd.videoQuality.contains(QStringLiteral("2160p")));
    EXPECT_TRUE(uhd.magnetUri.contains(QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")));

    const TorrentResult& hd = parsed->at(1);
    EXPECT_DOUBLE_EQ(hd.rating, 8.7);
    EXPECT_TRUE(hd.videoQuality.contains(QStringLiteral("1080p")));
    EXPECT_GT(uhd.videoQualityScore, hd.videoQualityScore);
}

// 4. 1337x
TEST(ProvidersOfflineTest, Provider1337xParsesSearchAndDetailMagnet) {
    const auto parsed = Provider1337x::parseSearchHtml(loadFixtureBytes(QStringLiteral("1337x_search.html")),
                                                       QStringLiteral("https://1337x.to"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& first = parsed->at(0);
    EXPECT_EQ(first.id, QStringLiteral("1337x:6012345"));
    EXPECT_EQ(first.category, Category::MoviesTV);
    EXPECT_EQ(first.seeders, 1450);
    EXPECT_EQ(first.leechers, 230);
    EXPECT_GT(first.sizeBytes, 18LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(first.uploadTime.isValid());
    EXPECT_TRUE(first.videoQuality.contains(QStringLiteral("2160p")));
    EXPECT_GT(first.audioQualityScore, 3000);

    const TorrentResult& second = parsed->at(1);
    EXPECT_EQ(second.category, Category::Games);
    EXPECT_TRUE(second.version.contains(QStringLiteral("v0.91")));

    const QString magnet = Provider1337x::parseDetailMagnetHtml(loadFixtureBytes(QStringLiteral("1337x_detail.html")));
    EXPECT_TRUE(magnet.startsWith(QStringLiteral("magnet:?xt=urn:btih:11223344556677889900AABBCCDDEEFF00112233")));
}

// 5. Nyaa
TEST(ProvidersOfflineTest, NyaaParsesRssXml) {
    const auto parsed =
        NyaaProvider::parseRssXml(loadFixtureBytes(QStringLiteral("nyaa_rss.xml")), QStringLiteral("https://nyaa.si"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& anime = parsed->at(0);
    EXPECT_EQ(anime.id, QStringLiteral("nyaa:1800001"));
    EXPECT_EQ(anime.category, Category::Anime);
    EXPECT_EQ(anime.seeders, 2145);
    EXPECT_EQ(anime.leechers, 112);
    EXPECT_GT(anime.sizeBytes, 1400000000LL);
    EXPECT_TRUE(anime.uploadTime.isValid());
    EXPECT_TRUE(anime.videoQuality.contains(QStringLiteral("1080p")));
    EXPECT_TRUE(anime.audioQuality.contains(QStringLiteral("FLAC")));

    const TorrentResult& ost = parsed->at(1);
    EXPECT_EQ(ost.category, Category::Music);
    EXPECT_EQ(ost.detailUrl, QStringLiteral("https://nyaa.si/view/1800002"));
    EXPECT_EQ(ost.torrentDownloadUrl, QStringLiteral("https://nyaa.si/download/1800002.torrent"));
}

// 6. Anna's Archive
TEST(ProvidersOfflineTest, AnnasArchiveParsesSearchHtml) {
    const auto parsed = AnnasArchiveProvider::parseSearchHtml(
        loadFixtureBytes(QStringLiteral("annas_archive_search.html")), QStringLiteral("https://annas-archive.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& first = parsed->at(0);
    EXPECT_EQ(first.providerId, QStringLiteral("annas_archive"));
    EXPECT_EQ(first.category, Category::Books);
    EXPECT_TRUE(first.title.contains(QStringLiteral("C++ Programming Language")));
    EXPECT_EQ(first.detailUrl, QStringLiteral("https://annas-archive.org/md5/0123456789abcdef0123456789abcdef"));
    EXPECT_GT(first.sizeBytes, 4LL * 1024LL * 1024LL);
    EXPECT_TRUE(first.version.contains(QStringLiteral("EPUB")));
    EXPECT_TRUE(first.version.contains(QStringLiteral("4th Edition")));

    const TorrentResult& second = parsed->at(1);
    EXPECT_TRUE(second.version.contains(QStringLiteral("PDF")));
}

// 7. LibGen
TEST(ProvidersOfflineTest, LibGenParsesTableHtml) {
    const auto parsed = LibGenProvider::parseSearchHtml(loadFixtureBytes(QStringLiteral("libgen_search.html")),
                                                        QStringLiteral("https://libgen.is"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& first = parsed->at(0);
    EXPECT_EQ(first.providerId, QStringLiteral("libgen"));
    EXPECT_EQ(first.category, Category::Books);
    EXPECT_EQ(first.title, QStringLiteral("The C Programming Language 2nd Edition"));
    EXPECT_TRUE(first.version.contains(QStringLiteral("PDF")));
    EXPECT_EQ(first.torrentDownloadUrl, QStringLiteral("https://libgen.is/repository_torrent/r_300101.torrent"));
    EXPECT_GT(first.sizeBytes, 3LL * 1024LL * 1024LL);
    EXPECT_EQ(first.uploadTime.date().year(), 1988);

    const TorrentResult& second = parsed->at(1);
    EXPECT_TRUE(second.version.contains(QStringLiteral("EPUB")));
    EXPECT_TRUE(second.magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:aaaa")));
}

// 8. FitGirl Repacks
TEST(ProvidersOfflineTest, FitGirlParsesWpPostsJson) {
    const auto parsed = FitGirlProvider::parseWpPostsJson(loadFixtureBytes(QStringLiteral("fitgirl_wp_posts.json")),
                                                          QStringLiteral("https://fitgirl-repacks.site"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& elden = parsed->at(0);
    EXPECT_EQ(elden.id, QStringLiteral("fitgirl:91024"));
    EXPECT_EQ(elden.category, Category::Games);
    EXPECT_TRUE(elden.title.contains(QStringLiteral("ELDEN RING")));
    EXPECT_TRUE(elden.version.contains(QStringLiteral("v1.12.2")));
    EXPECT_TRUE(elden.magnetUri.contains(QStringLiteral("99887766554433221100")));
    EXPECT_EQ(elden.torrentDownloadUrl, QStringLiteral("https://fitgirl-repacks.site/files/elden-ring.torrent"));
    EXPECT_GT(elden.sizeBytes, 47LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(elden.uploadTime.isValid());
}

// 9. Knaben
TEST(ProvidersOfflineTest, KnabenParsesSearchJson) {
    const auto parsed = KnabenProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("knaben_search.json")),
                                                        QStringLiteral("https://api.knaben.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& movie = parsed->at(0);
    EXPECT_EQ(movie.providerId, QStringLiteral("knaben"));
    EXPECT_EQ(movie.providerName, QStringLiteral("Knaben (1337x)"));
    EXPECT_EQ(movie.category, Category::MoviesTV);
    EXPECT_EQ(movie.seeders, 980);
    EXPECT_EQ(movie.leechers, 140);
    EXPECT_EQ(movie.sizeBytes, 25769803776LL);
    EXPECT_TRUE(movie.videoQuality.contains(QStringLiteral("2160p")));
    EXPECT_TRUE(movie.audioQuality.contains(QStringLiteral("DTS-HD MA")));
    EXPECT_TRUE(movie.version.contains(QStringLiteral("IMAX")));

    const TorrentResult& game = parsed->at(1);
    EXPECT_EQ(game.category, Category::Games);
    EXPECT_TRUE(game.version.contains(QStringLiteral("v4.1.1.5022896")));
}

// 10. Torznab
TEST(ProvidersOfflineTest, TorznabParsesXmlAttributes) {
    const auto parsed =
        TorznabProvider::parseTorznabXml(loadFixtureBytes(QStringLiteral("torznab_search.xml")),
                                         QStringLiteral("torznab_prowlarr"), QStringLiteral("My Prowlarr"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& movie = parsed->at(0);
    EXPECT_EQ(movie.providerId, QStringLiteral("torznab_prowlarr"));
    EXPECT_EQ(movie.providerName, QStringLiteral("My Prowlarr"));
    EXPECT_EQ(movie.category, Category::MoviesTV);
    EXPECT_EQ(movie.sizeBytes, 75161927680LL);
    EXPECT_EQ(movie.seeders, 410);
    EXPECT_EQ(movie.leechers, 45); // peers(455) - seeders(410)
    EXPECT_EQ(movie.imdbId, QStringLiteral("tt1856101"));
    EXPECT_EQ(movie.tmdbId, QStringLiteral("335984"));
    EXPECT_DOUBLE_EQ(movie.rating, 8.0);
    EXPECT_TRUE(movie.magnetUri.contains(QStringLiteral("5555666677778888")));
    EXPECT_GT(movie.videoQualityScore, 4400);
    EXPECT_GT(movie.audioQualityScore, 5000);

    const TorrentResult& anime = parsed->at(1);
    EXPECT_EQ(anime.category, Category::Anime);
    EXPECT_EQ(anime.seeders, 290);
    EXPECT_EQ(anime.leechers, 31);
}

// ProviderRegistry built-ins + dynamic Torznab sync
TEST(ProviderRegistryTest, BuiltinNineProvidersAndDynamicTorznabSync) {
    ProviderRegistry registry;
    const auto initial = registry.allProviders();
    EXPECT_EQ(initial.size(), 9u);

    for (const char* id :
         {"rutracker", "piratebay", "yts", "1337x", "nyaa", "annas_archive", "libgen", "fitgirl", "knaben"}) {
        EXPECT_NE(registry.findById(QString::fromLatin1(id)), nullptr) << "Missing built-in provider: " << id;
    }

    AppSettings settings;
    SiteConfig custom;
    custom.id = QStringLiteral("torznab_custom_1");
    custom.displayName = QStringLiteral("Local Prowlarr");
    custom.baseUrl = QStringLiteral("http://127.0.0.1:9696/1/api");
    custom.apiKey = QStringLiteral("apikey123");
    custom.isTorznab = true;
    settings.torznabSites.append(custom);

    registry.syncWithSettings(settings);
    EXPECT_EQ(registry.allProviders().size(), 10u);
    const auto found = registry.findById(QStringLiteral("torznab_custom_1"));
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->displayName(), QStringLiteral("Local Prowlarr"));

    // Clearing torznabSites removes dynamic provider cleanly.
    settings.torznabSites.clear();
    registry.syncWithSettings(settings);
    EXPECT_EQ(registry.allProviders().size(), 9u);
    EXPECT_EQ(registry.findById(QStringLiteral("torznab_custom_1")), nullptr);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

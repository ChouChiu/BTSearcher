// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/AuthService.h"
#include "features/providers/ProviderRegistry.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/DodiProvider.h"
#include "features/providers/games/FitGirlProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/rutracker/RuTrackerProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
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
    YtsProvider provider;
    EXPECT_EQ(provider.defaultBaseUrl(), QStringLiteral("https://movies-api.accel.li"));

    const auto parsed = YtsProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("yts_movies.json")),
                                                     QStringLiteral("https://movies-api.accel.li"));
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

// 6. LibGen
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

// 11. ByrutGame (Suggest JSON + Detail HTML)
TEST(ProvidersOfflineTest, ByrutGameParsesSuggestJsonAndDetailHtml) {
    const auto parsed = ByrutGameProvider::parseSuggestJson(loadFixtureBytes(QStringLiteral("byrutgame_suggest.json")),
                                                            QStringLiteral("https://byrutgame.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    // Third item has no_torrent: true and must be skipped.
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& cp = parsed->at(0);
    EXPECT_EQ(cp.id, QStringLiteral("byrutgame:4512"));
    EXPECT_EQ(cp.providerId, QStringLiteral("byrutgame"));
    EXPECT_EQ(cp.category, Category::Games);
    EXPECT_EQ(cp.detailUrl, QStringLiteral("https://byrutgame.org/4512-cyberpunk-2077.html"));
    EXPECT_EQ(cp.posterUrl, QStringLiteral("https://byrutgame.org/uploads/posts/cyberpunk2077.jpg"));
    EXPECT_TRUE(cp.extraTags.contains(QStringLiteral("RU Voice")));
    EXPECT_TRUE(cp.extraTags.contains(QStringLiteral("2020")));

    const TorrentResult& bg3 = parsed->at(1);
    EXPECT_TRUE(bg3.extraTags.contains(QStringLiteral("RU Text")));
    EXPECT_TRUE(bg3.extraTags.contains(QStringLiteral("LAN/Co-op")));
    EXPECT_EQ(bg3.posterUrl, QStringLiteral("https://cdn.byrutgame.org/bg3.jpg"));

    const TorrentResult detailed = ByrutGameProvider::parseDetailHtml(
        loadFixtureBytes(QStringLiteral("byrutgame_detail.html")), cp, QStringLiteral("https://byrutgame.org"));
    EXPECT_EQ(detailed.torrentDownloadUrl, QStringLiteral("https://byrutgame.org/index.php?do=download&id=98765"));
    EXPECT_TRUE(detailed.version.contains(QStringLiteral("v2.12a")));
    EXPECT_FALSE(detailed.versionSortKey.isEmpty());
    EXPECT_GT(detailed.sizeBytes, 80LL * 1024LL * 1024LL * 1024LL);
    EXPECT_DOUBLE_EQ(detailed.rating, 8.5);
    EXPECT_TRUE(detailed.magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:AABBCCDD")));
}

// 12. DODI Repacks
TEST(ProvidersOfflineTest, DodiParsesWpPostsJson) {
    const auto parsed = DodiProvider::parseWpPostsJson(loadFixtureBytes(QStringLiteral("dodi_wp_posts.json")),
                                                       QStringLiteral("https://dodi-repacks.site"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& wukong = parsed->at(0);
    EXPECT_EQ(wukong.id, QStringLiteral("dodi:55101"));
    EXPECT_EQ(wukong.providerId, QStringLiteral("dodi"));
    EXPECT_EQ(wukong.category, Category::Games);
    EXPECT_TRUE(wukong.title.contains(QStringLiteral("Black Myth: Wukong")));
    EXPECT_TRUE(wukong.version.contains(QStringLiteral("v1.0.8.14860")));
    EXPECT_GT(wukong.sizeBytes, 74LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(wukong.magnetUri.contains(QStringLiteral("102030405060708090a0")));
    EXPECT_EQ(wukong.torrentDownloadUrl, QStringLiteral("https://dodi-repacks.site/torrents/bmw-dodi.torrent"));
    EXPECT_TRUE(wukong.extraTags.contains(QStringLiteral("DODI Repack")));

    const TorrentResult& ghost = parsed->at(1);
    EXPECT_TRUE(ghost.version.contains(QStringLiteral("v1053.0.0515.1048")));
    EXPECT_GT(ghost.sizeBytes, 35LL * 1024LL * 1024LL * 1024LL);
}

// 13. EZTV (API JSON + HTML fallback)
TEST(ProvidersOfflineTest, EztvParsesApiJsonAndSearchHtml) {
    const auto apiParsed = EztvProvider::parseApiJson(loadFixtureBytes(QStringLiteral("eztv_api.json")),
                                                      QStringLiteral("https://eztvx.to"));
    ASSERT_TRUE(apiParsed.has_value()) << apiParsed.error().toStdString();
    ASSERT_EQ(apiParsed->size(), 2);

    const TorrentResult& ep6 = apiParsed->at(0);
    EXPECT_EQ(ep6.id, QStringLiteral("eztv:2010501"));
    EXPECT_EQ(ep6.providerId, QStringLiteral("eztv"));
    EXPECT_EQ(ep6.category, Category::MoviesTV);
    EXPECT_EQ(ep6.imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(ep6.seeders, 420);
    EXPECT_EQ(ep6.leechers, 68);
    EXPECT_EQ(ep6.sizeBytes, 5368709120LL);
    EXPECT_EQ(ep6.posterUrl, QStringLiteral("https://ezimg.ch/thumbs/got_s08e06_large.jpg"));
    EXPECT_TRUE(ep6.videoQuality.contains(QStringLiteral("2160p")));
    EXPECT_GT(ep6.audioQualityScore, 2800);

    const TorrentResult& ep5 = apiParsed->at(1);
    EXPECT_TRUE(ep5.magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:1234567890abcdef")));
    EXPECT_EQ(ep5.detailUrl, QStringLiteral("https://eztvx.to/ep/2010502/game-of-thrones-s08e05-1080p/"));

    const auto htmlParsed = EztvProvider::parseSearchHtml(loadFixtureBytes(QStringLiteral("eztv_search.html")),
                                                          QStringLiteral("https://eztvx.to"));
    ASSERT_TRUE(htmlParsed.has_value()) << htmlParsed.error().toStdString();
    ASSERT_EQ(htmlParsed->size(), 1);

    const TorrentResult& sev = htmlParsed->at(0);
    EXPECT_EQ(sev.id, QStringLiteral("eztv:2500111"));
    EXPECT_EQ(sev.seeders, 835);
    EXPECT_GT(sev.sizeBytes, 2LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(sev.uploadTime.isValid());
    EXPECT_TRUE(sev.magnetUri.contains(QStringLiteral("00112233445566778899")));
    EXPECT_EQ(sev.torrentDownloadUrl, QStringLiteral("https://eztvx.to/torrents/severance-s02e01.torrent"));
}

// 14. Mikan
TEST(ProvidersOfflineTest, MikanParsesRssXml) {
    const auto parsed = MikanProvider::parseRssXml(loadFixtureBytes(QStringLiteral("mikan_rss.xml")),
                                                   QStringLiteral("https://mikanani.me"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 1);

    const TorrentResult& item = parsed->at(0);
    EXPECT_EQ(item.providerId, QStringLiteral("mikan"));
    EXPECT_EQ(item.category, Category::Anime);
    EXPECT_EQ(item.infoHash, QStringLiteral("1a2b3c4d5e6f708090a0b0c0d0e0f01122334455"));
    EXPECT_TRUE(item.magnetUri.contains(item.infoHash));
    EXPECT_EQ(item.sizeBytes, 734003200LL);
    EXPECT_TRUE(item.uploadTime.isValid());
    EXPECT_TRUE(item.videoQuality.contains(QStringLiteral("1080p")));
}

// 15-17. AnimeRssProvider: DMHY, AcgnX, AnimeGarden
TEST(ProvidersOfflineTest, AnimeRssParsesDmhyAcgnxAndAnimeGarden) {
    // DMHY
    const AnimeRssSpec dmhySpec = AnimeRssProvider::dmhySpec();
    const auto dmhy = AnimeRssProvider::parseRssXml(loadFixtureBytes(QStringLiteral("dmhy_rss.xml")), dmhySpec.id,
                                                    dmhySpec.displayName, dmhySpec.defaultBaseUrl);
    ASSERT_TRUE(dmhy.has_value()) << dmhy.error().toStdString();
    ASSERT_EQ(dmhy->size(), 2);
    EXPECT_EQ(dmhy->at(0).providerId, QStringLiteral("dmhy"));
    EXPECT_EQ(dmhy->at(0).category, Category::Anime);
    EXPECT_EQ(dmhy->at(0).infoHash, QStringLiteral("mfrggzdfmztwq2lknnwg23tpobyxe43u"));
    // Ignores length="1" dummy and extracts 16.5 GB from description
    EXPECT_GT(dmhy->at(0).sizeBytes, 16LL * 1024LL * 1024LL * 1024LL);
    EXPECT_EQ(dmhy->at(1).category, Category::Music);

    // AcgnX
    const AnimeRssSpec acgnxSpec = AnimeRssProvider::acgnxSpec();
    const auto acgnx = AnimeRssProvider::parseRssXml(loadFixtureBytes(QStringLiteral("acgnx_rss.xml")), acgnxSpec.id,
                                                     acgnxSpec.displayName, acgnxSpec.defaultBaseUrl);
    ASSERT_TRUE(acgnx.has_value()) << acgnx.error().toStdString();
    ASSERT_EQ(acgnx->size(), 2);
    EXPECT_EQ(acgnx->at(0).providerId, QStringLiteral("acgnx"));
    EXPECT_EQ(acgnx->at(0).category, Category::Anime);
    EXPECT_GT(acgnx->at(0).sizeBytes, 7LL * 1024LL * 1024LL * 1024LL);
    EXPECT_EQ(acgnx->at(1).category, Category::Books);

    // AnimeGarden
    const AnimeRssSpec gardenSpec = AnimeRssProvider::animeGardenSpec();
    const auto garden = AnimeRssProvider::parseRssXml(loadFixtureBytes(QStringLiteral("animegarden_rss.xml")),
                                                      gardenSpec.id, gardenSpec.displayName, gardenSpec.defaultBaseUrl);
    ASSERT_TRUE(garden.has_value()) << garden.error().toStdString();
    ASSERT_EQ(garden->size(), 1);
    EXPECT_EQ(garden->at(0).providerId, QStringLiteral("animegarden"));
    EXPECT_EQ(garden->at(0).category, Category::Anime);
    EXPECT_EQ(garden->at(0).sizeBytes, 24696061952LL);
    EXPECT_TRUE(garden->at(0).uploadTime.isValid());
}

// 18. Torrents-CSV
TEST(ProvidersOfflineTest, TorrentsCsvParsesSearchJson) {
    const auto parsed = TorrentsCsvProvider::parseSearchJson(
        loadFixtureBytes(QStringLiteral("torrents_csv_search.json")), QStringLiteral("https://torrents-csv.com"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& ubuntu = parsed->at(0);
    EXPECT_EQ(ubuntu.providerId, QStringLiteral("torrents_csv"));
    EXPECT_EQ(ubuntu.category, Category::Software);
    EXPECT_EQ(ubuntu.sizeBytes, 6123683840LL);
    EXPECT_EQ(ubuntu.seeders, 3200);
    EXPECT_EQ(ubuntu.leechers, 180);
    EXPECT_TRUE(ubuntu.magnetUri.contains(QStringLiteral("77889900aabbccddeeff")));

    const TorrentResult& dune = parsed->at(1);
    EXPECT_EQ(dune.category, Category::MoviesTV);
    EXPECT_GT(dune.videoQualityScore, 4400);
    EXPECT_GT(dune.audioQualityScore, 5000);
}

// 19. SolidTorrents
TEST(ProvidersOfflineTest, SolidTorrentsParsesSearchJson) {
    const auto parsed = SolidTorrentsProvider::parseSearchJson(
        loadFixtureBytes(QStringLiteral("solidtorrents_search.json")), QStringLiteral("https://solidtorrents.to"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& movie = parsed->at(0);
    EXPECT_EQ(movie.id, QStringLiteral("solidtorrents:st-9001"));
    EXPECT_EQ(movie.providerId, QStringLiteral("solidtorrents"));
    EXPECT_EQ(movie.category, Category::MoviesTV);
    EXPECT_EQ(movie.sizeBytes, 32212254720LL);
    EXPECT_EQ(movie.seeders, 740);
    EXPECT_EQ(movie.leechers, 55);
    EXPECT_EQ(movie.detailUrl, QStringLiteral("https://solidtorrents.to/torrents/st-9001"));
    EXPECT_TRUE(movie.extraTags.contains(QStringLiteral("Verified")));
    EXPECT_TRUE(movie.uploadTime.isValid());

    const TorrentResult& book = parsed->at(1);
    EXPECT_EQ(book.category, Category::Books);
    // createdAt is null, falls back to updatedAt
    EXPECT_TRUE(book.uploadTime.isValid());
    EXPECT_EQ(book.uploadTime.date().month(), 5);
}

// 20. Internet Archive
TEST(ProvidersOfflineTest, InternetArchiveParsesSearchJson) {
    const auto parsed = InternetArchiveProvider::parseSearchJson(
        loadFixtureBytes(QStringLiteral("archive_org_search.json")), QStringLiteral("https://archive.org"));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().toStdString();
    ASSERT_EQ(parsed->size(), 2);

    const TorrentResult& book = parsed->at(0);
    EXPECT_EQ(book.id, QStringLiteral("archive_org:the-art-of-computer-programming-vol1"));
    EXPECT_EQ(book.providerId, QStringLiteral("archive_org"));
    EXPECT_EQ(book.category, Category::Books);
    EXPECT_EQ(book.detailUrl, QStringLiteral("https://archive.org/details/the-art-of-computer-programming-vol1"));
    EXPECT_EQ(book.torrentDownloadUrl,
              QStringLiteral("https://archive.org/download/the-art-of-computer-programming-vol1/"
                             "the-art-of-computer-programming-vol1_archive.torrent"));
    EXPECT_EQ(book.sizeBytes, 48234496LL);
    EXPECT_DOUBLE_EQ(book.rating, 9.6); // 4.8 * 2.0
    EXPECT_EQ(book.overview, QStringLiteral("Donald E. Knuth"));

    const TorrentResult& movie = parsed->at(1);
    EXPECT_EQ(movie.category, Category::MoviesTV);
    EXPECT_DOUBLE_EQ(movie.rating, 9.0);
    EXPECT_EQ(movie.uploadTime.date().year(), 1968);
}

// ProviderRegistry built-ins + dynamic Torznab sync
TEST(ProviderRegistryTest, BuiltinEighteenProvidersAndDynamicTorznabSync) {
    ProviderRegistry registry;
    const auto initial = registry.allProviders();
    EXPECT_EQ(initial.size(), 18u);

    for (const char* id :
         {"rutracker", "piratebay", "yts", "1337x", "nyaa", "libgen", "fitgirl", "knaben", "byrutgame", "dodi", "eztv",
          "mikan", "dmhy", "acgnx", "animegarden", "torrents_csv", "solidtorrents", "archive_org"}) {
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
    EXPECT_EQ(registry.allProviders().size(), 19u);
    const auto found = registry.findById(QStringLiteral("torznab_custom_1"));
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->displayName(), QStringLiteral("Local Prowlarr"));

    // Clearing torznabSites removes dynamic provider cleanly.
    settings.torznabSites.clear();
    registry.syncWithSettings(settings);
    EXPECT_EQ(registry.allProviders().size(), 18u);
    EXPECT_EQ(registry.findById(QStringLiteral("torznab_custom_1")), nullptr);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

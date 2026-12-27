// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"
#include "features/providers/aggregator/Bt4gProvider.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/LimeTorrentsProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/anime/SubsPleaseProvider.h"
#include "features/providers/books/AudiobookBayProvider.h"
#include "features/providers/books/GutenbergProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibriVoxProvider.h"
#include "features/providers/games/ByXatabProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/DodiProvider.h"
#include "features/providers/games/FitGirlProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
#include "features/providers/yts/YtsProvider.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <gtest/gtest.h>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

// 1. New Books / Audiobooks / Games / Anime / Aggregator / NSFW Offline Fixtures
TEST(ProvidersOfflineTest, NewProvidersParseFixturesCorrectly) {
    // Project Gutenberg OPDS (skips subsection entries, marks Direct)
    const auto gutenberg = GutenbergProvider::parseOpdsAtomXml(loadFixtureBytes(QStringLiteral("gutenberg_opds.xml")));
    ASSERT_TRUE(gutenberg.has_value()) << gutenberg.error().toStdString();
    ASSERT_EQ(gutenberg->size(), 1);
    EXPECT_EQ(gutenberg->at(0).providerId, QStringLiteral("gutenberg"));
    EXPECT_TRUE(gutenberg->at(0).isDirectDownload);
    EXPECT_TRUE(gutenberg->at(0).torrentDownloadUrl.contains(QStringLiteral("/ebooks/84.epub3.images")));

    // LibriVox (derives IA .torrent when archive URL is present)
    const auto librivox = LibriVoxProvider::parseBooksJson(loadFixtureBytes(QStringLiteral("librivox_books.json")));
    ASSERT_TRUE(librivox.has_value()) << librivox.error().toStdString();
    ASSERT_EQ(librivox->size(), 1);
    EXPECT_EQ(librivox->at(0).providerId, QStringLiteral("librivox"));
    EXPECT_FALSE(librivox->at(0).isDirectDownload);
    EXPECT_EQ(librivox->at(0).torrentDownloadUrl,
              QStringLiteral("https://archive.org/download/frankenstein_shelley/frankenstein_shelley_archive.torrent"));

    // AudiobookBay search + detail infoHash extraction
    const auto abbList =
        AudiobookBayProvider::parseSearchHtml(loadFixtureBytes(QStringLiteral("audiobookbay_search.html")));
    ASSERT_TRUE(abbList.has_value()) << abbList.error().toStdString();
    ASSERT_EQ(abbList->size(), 1);
    EXPECT_GT(abbList->at(0).sizeBytes, 600LL * 1024LL * 1024LL);
    const auto abbDetail = AudiobookBayProvider::parseDetailHtml(
        abbList->at(0), loadFixtureBytes(QStringLiteral("audiobookbay_detail.html")));
    ASSERT_TRUE(abbDetail.has_value());
    EXPECT_EQ(abbDetail->infoHash, QStringLiteral("061850ead3eb6f1c5c6d8420211b4bbf2d4ee3e2"));
    EXPECT_TRUE(abbDetail->magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:061850ead3")));

    // ByXatab search + detail .torrent extraction
    const auto xatabList = ByXatabProvider::parseSearchHtml(loadFixtureBytes(QStringLiteral("byxatab_search.html")));
    ASSERT_TRUE(xatabList.has_value()) << xatabList.error().toStdString();
    ASSERT_EQ(xatabList->size(), 1);
    const auto xatabDetail =
        ByXatabProvider::parseDetailHtml(xatabList->at(0), loadFixtureBytes(QStringLiteral("byxatab_detail.html")));
    ASSERT_TRUE(xatabDetail.has_value());
    EXPECT_EQ(xatabDetail->torrentDownloadUrl, QStringLiteral("https://byxatab.com/index.php?do=download&id=20413"));

    // SubsPlease JSON API
    const auto subs = SubsPleaseProvider::parseSearchJson(loadFixtureBytes(QStringLiteral("subsplease_search.json")));
    ASSERT_TRUE(subs.has_value()) << subs.error().toStdString();
    ASSERT_EQ(subs->size(), 2);
    EXPECT_EQ(subs->at(0).releaseGroup, QStringLiteral("SubsPlease"));
    EXPECT_EQ(subs->at(0).sizeBytes, 1450000000LL);

    // BT4G RSS
    const auto bt4g = Bt4gProvider::parseRssXml(loadFixtureBytes(QStringLiteral("bt4g_rss.xml")));
    ASSERT_TRUE(bt4g.has_value()) << bt4g.error().toStdString();
    ASSERT_EQ(bt4g->size(), 1);
    EXPECT_EQ(bt4g->at(0).infoHash, QStringLiteral("9ebcf0d1529875a0b29dfe2230e41f1620909baf"));
    EXPECT_GT(bt4g->at(0).sizeBytes, 5LL * 1024LL * 1024LL * 1024LL);

    // LimeTorrents RSS
    const auto lime = LimeTorrentsProvider::parseRssXml(loadFixtureBytes(QStringLiteral("limetorrents_rss.xml")));
    ASSERT_TRUE(lime.has_value()) << lime.error().toStdString();
    ASSERT_EQ(lime->size(), 1);
    EXPECT_EQ(lime->at(0).seeders, 180);
    EXPECT_EQ(lime->at(0).leechers, 43);
    EXPECT_EQ(lime->at(0).sizeBytes, 6482409472LL);
    EXPECT_EQ(lime->at(0).infoHash, QStringLiteral("5b1e0d988fc7a0c9e99bd852071681a59974b39f"));

    // KissSub RSS (40-hex hash extracted from link URL)
    const auto kisssub =
        AnimeRssProvider::parseRssXml(loadFixtureBytes(QStringLiteral("kisssub_rss.xml")), QStringLiteral("kisssub"),
                                      QStringLiteral("KissSub"), QStringLiteral("https://www.kisssub.org"));
    ASSERT_TRUE(kisssub.has_value()) << kisssub.error().toStdString();
    ASSERT_EQ(kisssub->size(), 1);
    EXPECT_EQ(kisssub->at(0).infoHash, QStringLiteral("8e4e8471b226e311eb7b3b77476eec7834052dbd"));

    // TokyoTosho closing-only empty RSS fragment returns empty list instead of XML parse error
    const auto ttEmpty =
        AnimeRssProvider::parseRssXml(QByteArray("</channel>\r\n</rss>\n"), QStringLiteral("tokyotosho"),
                                      QStringLiteral("TokyoTosho"), QStringLiteral("https://www.tokyotosho.info"));
    ASSERT_TRUE(ttEmpty.has_value()) << ttEmpty.error().toStdString();
    EXPECT_TRUE(ttEmpty->isEmpty());

    // TokyoTosho prefers original/Japanese title when available in metadata
    SearchQuery ttQuery;
    ttQuery.effectiveQuery = QStringLiteral("学生会也有洞！");
    MetadataInfo ttMeta;
    ttMeta.title = QStringLiteral("学生会也有洞！");
    ttMeta.originalTitle = QStringLiteral("生徒会にも穴はある！");
    ttQuery.metadata = ttMeta;
    EXPECT_EQ(AnimeRssProvider::selectSearchTerm(ttQuery, true), QStringLiteral("生徒会にも穴はある！"));
    EXPECT_EQ(AnimeRssProvider::selectSearchTerm(ttQuery, false), QStringLiteral("学生会也有洞！"));

    // Sukebei Nyaa NSFW metadata
    NyaaProvider sukebei(NyaaProvider::sukebeiSpec());
    EXPECT_EQ(sukebei.id(), QStringLiteral("sukebei"));
    EXPECT_TRUE(sukebei.isNsfw());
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

TEST(PirateBayProviderTest, SkipsPureCjkQueryAndFallsBackToLatinAlias) {
    // Pure CJK query without Latin alias -> empty term (skip request to avoid TPB Top-100 pollution).
    SearchQuery pureCjk;
    pureCjk.rawQuery = QStringLiteral("学生会也有洞！");
    pureCjk.effectiveQuery = QStringLiteral("学生会也有洞！");
    MetadataInfo cjkMeta;
    cjkMeta.idType = MetadataIdType::Bangumi;
    cjkMeta.bangumiId = QStringLiteral("554779");
    cjkMeta.title = QStringLiteral("学生会也有洞！");
    cjkMeta.originalTitle = QStringLiteral("生徒会にも穴はある！");
    cjkMeta.searchAliases = {QStringLiteral("学生会也有洞！"), QStringLiteral("生徒会にも穴はある！")};
    pureCjk.metadata = cjkMeta;
    EXPECT_TRUE(PirateBayProvider::selectSearchTerm(pureCjk).isEmpty());

    // CJK query WITH a Latin/romaji alias -> falls back cleanly to the Latin alias.
    SearchQuery withLatinAlias = pureCjk;
    withLatinAlias.metadata->searchAliases.append(QStringLiteral("Seitokai ni mo Ana wa Aru!"));
    EXPECT_EQ(PirateBayProvider::selectSearchTerm(withLatinAlias), QStringLiteral("Seitokai ni mo Ana wa Aru!"));

    // Direct IMDb ID always takes priority.
    SearchQuery withImdb = pureCjk;
    withImdb.metadata->imdbId = QStringLiteral("tt0816692");
    EXPECT_EQ(PirateBayProvider::selectSearchTerm(withImdb), QStringLiteral("tt0816692"));

    // Normal Latin query passes through unchanged.
    SearchQuery latinQuery;
    latinQuery.effectiveQuery = QStringLiteral("Dune Part Two 2024");
    EXPECT_EQ(PirateBayProvider::selectSearchTerm(latinQuery), QStringLiteral("Dune Part Two 2024"));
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

// 4. Nyaa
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

// 5. FitGirl Repacks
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
    // RFC 4648 Base32 "MFRGGZDFMZTWQ2LKNNWG23TPOBYXE43U" normalizes to canonical 40-char hex
    EXPECT_EQ(dmhy->at(0).infoHash, QStringLiteral("6162636465666768696a6b6c6d6e6f7071727374"));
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

    // Query sanitization for PostgreSQL tsquery syntax characters (avoid HTTP 500 on ':')
    SearchQuery colonQuery;
    colonQuery.effectiveQuery = QStringLiteral("Cities:Skyline & (II) | !DLC*?");
    const QUrl sanitizedUrl =
        TorrentsCsvProvider::buildSearchUrl(colonQuery, QStringLiteral("https://torrents-csv.com"));
    ASSERT_TRUE(sanitizedUrl.isValid());
    const QString sanitizedQ = QUrlQuery(sanitizedUrl).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded);
    EXPECT_EQ(sanitizedQ, QStringLiteral("Cities Skyline II DLC"));

    SearchQuery punctOnlyQuery;
    punctOnlyQuery.effectiveQuery = QStringLiteral(":::&|!()");
    EXPECT_FALSE(
        TorrentsCsvProvider::buildSearchUrl(punctOnlyQuery, QStringLiteral("https://torrents-csv.com")).isValid());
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

    // Query sanitization for Lucene/Solr field operators (keep mediatype:... and isbn:... intact)
    SearchQuery solrColonQuery;
    solrColonQuery.effectiveQuery = QStringLiteral("Cities:Skyline + (Remastered) ^2");
    solrColonQuery.category = Category::Games;
    const QUrl archiveUrl = InternetArchiveProvider::buildSearchUrl(solrColonQuery);
    ASSERT_TRUE(archiveUrl.isValid());
    const QString archiveQ = QUrlQuery(archiveUrl).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded);
    EXPECT_EQ(archiveQ, QStringLiteral("mediatype:software AND (Cities Skyline Remastered 2)"));

    SearchQuery isbnQuery;
    isbnQuery.category = Category::Books;
    MetadataInfo bookMeta;
    bookMeta.idType = MetadataIdType::Isbn;
    bookMeta.isbn = QStringLiteral("9780131103627");
    isbnQuery.metadata = bookMeta;
    const QUrl isbnUrl = InternetArchiveProvider::buildSearchUrl(isbnQuery);
    ASSERT_TRUE(isbnUrl.isValid());
    EXPECT_EQ(QUrlQuery(isbnUrl).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded),
              QStringLiteral("mediatype:texts AND isbn:9780131103627"));

    SearchQuery punctOnly;
    punctOnly.effectiveQuery = QStringLiteral(":::()[]{}");
    EXPECT_FALSE(InternetArchiveProvider::buildSearchUrl(punctOnly).isValid());
}

// ProviderRegistry built-ins + dynamic Torznab sync
TEST(ProviderRegistryTest, BuiltinTwentySevenProvidersAndDynamicTorznabSync) {
    ProviderRegistry registry;
    const auto initial = registry.allProviders();
    EXPECT_EQ(initial.size(), 27u);

    for (const char* id :
         {"piratebay",    "yts",           "eztv",      "nyaa",       "mikan",        "dmhy",        "acgnx",
          "animegarden",  "acgrip",        "kisssub",   "subsplease", "tokyotosho",   "archive_org", "gutenberg",
          "librivox",     "audiobookbay",  "fitgirl",   "byrutgame",  "dodi",         "byxatab",     "knaben",
          "torrents_csv", "solidtorrents", "bitsearch", "bt4g",       "limetorrents", "sukebei"}) {
        EXPECT_NE(registry.findById(QString::fromLatin1(id)), nullptr) << "Missing built-in provider: " << id;
    }

    const auto sukebei = registry.findById(QStringLiteral("sukebei"));
    ASSERT_NE(sukebei, nullptr);
    EXPECT_TRUE(sukebei->isNsfw());

    AppSettings settings;
    SiteConfig custom;
    custom.id = QStringLiteral("torznab_custom_1");
    custom.displayName = QStringLiteral("Local Prowlarr");
    custom.baseUrl = QStringLiteral("http://127.0.0.1:9696/1/api");
    custom.apiKey = QStringLiteral("apikey123");
    custom.isTorznab = true;
    settings.torznabSites.append(custom);

    registry.syncWithSettings(settings);
    EXPECT_EQ(registry.allProviders().size(), 28u);
    const auto found = registry.findById(QStringLiteral("torznab_custom_1"));
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->displayName(), QStringLiteral("Local Prowlarr"));

    // Clearing torznabSites removes dynamic provider cleanly.
    settings.torznabSites.clear();
    registry.syncWithSettings(settings);
    EXPECT_EQ(registry.allProviders().size(), 27u);
    EXPECT_EQ(registry.findById(QStringLiteral("torznab_custom_1")), nullptr);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

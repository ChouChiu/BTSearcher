// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"
#include "features/providers/aggregator/RuTorProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TheRarbgProvider.h"
#include "features/providers/aggregator/TorrentDownloadsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/books/ArxivProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/books/StandardEbooksProvider.h"
#include "features/providers/common/WordPressPostProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/HShopProvider.h"
#include "features/providers/games/VimmsLairProvider.h"
#include "features/providers/music/CcMixterProvider.h"
#include "features/providers/music/MetalTrackerProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/TorrentioProvider.h"

#include <QCoreApplication>

#include <gtest/gtest.h>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

TEST(ProviderRegistryTest, RegistersFiftyUniqueBuiltinsAndSyncsTorznab) {
    ProviderRegistry registry;
    const auto builtins = registry.allProviders();
    EXPECT_EQ(builtins.size(), 50U);
    EXPECT_EQ(registry.findById(QStringLiteral("bitsearch")), nullptr);

    const char* expectedNewIds[] = {
        "torrentio",       "freegog", "steamrip",  "vimms_lair",   "hshop",    "libgen",
        "standard_ebooks", "arxiv",   "getcomics", "metaltracker", "ccmixter",
    };
    for (const char* id : expectedNewIds) {
        EXPECT_NE(registry.findById(QString::fromLatin1(id)), nullptr) << "Missing provider: " << id;
    }

    const auto sukebei = registry.findById(QStringLiteral("sukebei"));
    ASSERT_NE(sukebei, nullptr);
    EXPECT_TRUE(sukebei->isNsfw());

    AppSettings settings;
    SiteConfig custom;
    custom.id = QStringLiteral("torznab_custom_1");
    custom.displayName = QStringLiteral("Custom Torznab");
    custom.baseUrl = QStringLiteral("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab");
    custom.isTorznab = true;
    settings.torznabSites.append(custom);

    registry.syncWithSettings(settings);
    EXPECT_NE(registry.findById(QStringLiteral("torznab_custom_1")), nullptr);
    EXPECT_EQ(registry.allProviders().size(), 51U);
}

TEST(WordPressPostProviderTest, ParsesStandardBase64MagnetAndDirectPosts) {
    const QByteArray freeGogJson = R"([
        {
            "id": 32776,
            "date_gmt": "2026-05-24T00:00:00",
            "link": "https://freegogpcgames.com/32776/along-the-edge/",
            "title": {"rendered": "Along the Edge v1.1"},
            "content": {"rendered": "<p>Size: 1.45 GB</p><a href=\"https://gdl.freegogpcgames.xyz/download-gen.php?url=v1.bWFnbmV0Oj94dD11cm46YnRpaDo3NjY3N0IzNjg1NTFEMTEwMUUyNTA1QzNFNDZBRDU5QzIyNjk1MkU3.sig\">Download</a>"},
            "excerpt": {"rendered": "<p>Visual novel</p>"}
        }
    ])";
    const auto gog = WordPressPostProvider::parseWpPostsJson(WordPressPostProvider::freeGogSpec(), freeGogJson,
                                                             QStringLiteral("https://freegogpcgames.com"));
    ASSERT_TRUE(gog.has_value()) << gog.error().toStdString();
    ASSERT_EQ(gog->size(), 1);
    EXPECT_EQ(gog->at(0).infoHash, QStringLiteral("76677b368551d1101e2505c3e46ad59c226952e7"));
    EXPECT_FALSE(gog->at(0).isDirectDownload);
    EXPECT_GT(gog->at(0).sizeBytes, 1024LL * 1024LL * 1024LL);

    const QByteArray steamRipJson = R"([
        {
            "id": 59703,
            "date_gmt": "2026-10-08T12:00:00",
            "link": "https://steamrip.com/elden-ring-free-download/",
            "title": {"rendered": "Elden Ring Free Download"},
            "content": {"rendered": "<p>Game Size: 48.2 GB</p><a href=\"https://gofile.io/d/jPv6zl3m\">GOFILE</a>"},
            "excerpt": {"rendered": "<p>Action RPG</p>"}
        }
    ])";
    const auto rip = WordPressPostProvider::parseWpPostsJson(WordPressPostProvider::steamRipSpec(), steamRipJson,
                                                             QStringLiteral("https://steamrip.com"));
    ASSERT_TRUE(rip.has_value());
    ASSERT_EQ(rip->size(), 1);
    EXPECT_TRUE(rip->at(0).isDirectDownload);
    EXPECT_EQ(rip->at(0).torrentDownloadUrl, QStringLiteral("https://gofile.io/d/jPv6zl3m"));
}

TEST(NewProvidersTest, ParsesTorrentioArxivCcMixterAndMetalTracker) {
    const QByteArray torrentioJson = R"({
        "streams": [{
            "name": "Torrentio\n4k DV | HDR",
            "title": "The.Matrix.1999.2160p.UHD.BluRay.HDR.TrueHD.Atmos\n\ud83d\udc64 402 \ud83d\udcbe 18.45 GB \u2699\ufe0f RARBG",
            "infoHash": "61065EA115B7CC3E8DB9FB5AB1F6F327F08BD1C9",
            "sources": ["tracker:udp://tracker.opentrackr.org:1337/announce"]
        }]
    })";
    const auto tio = TorrentioProvider::parseStreamsJson(torrentioJson, QStringLiteral("tt0133093"));
    ASSERT_TRUE(tio.has_value()) << tio.error().toStdString();
    ASSERT_EQ(tio->size(), 1);
    EXPECT_EQ(tio->at(0).infoHash, QStringLiteral("61065ea115b7cc3e8db9fb5ab1f6f327f08bd1c9"));
    EXPECT_EQ(tio->at(0).seeders, 402);
    EXPECT_GT(tio->at(0).sizeBytes, 18LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(tio->at(0).magnetUri.startsWith(QStringLiteral("magnet:?xt=urn:btih:61065ea115")));

    const QByteArray arxivXml = R"(<?xml version="1.0" encoding="UTF-8"?>
        <feed xmlns="http://www.w3.org/2005/Atom">
          <entry>
            <id>http://arxiv.org/abs/1706.03762v7</id>
            <published>2017-06-12T17:57:34Z</published>
            <title>Attention Is All You Need</title>
            <summary>The dominant sequence transduction models...</summary>
            <author><name>Ashish Vaswani</name></author>
            <link title="pdf" href="https://arxiv.org/pdf/1706.03762v7" rel="related" type="application/pdf"/>
            <category term="cs.CL"/>
          </entry>
        </feed>)";
    const auto arxiv = ArxivProvider::parseAtomXml(arxivXml);
    ASSERT_TRUE(arxiv.has_value());
    ASSERT_EQ(arxiv->size(), 1);
    EXPECT_TRUE(arxiv->at(0).isDirectDownload);
    EXPECT_EQ(arxiv->at(0).torrentDownloadUrl, QStringLiteral("https://arxiv.org/pdf/1706.03762v7"));

    const QByteArray ccJson = R"([{
        "upload_id": "71617",
        "upload_name": "Just fine",
        "user_real_name": "Reiswerk",
        "license_name": "CC BY 3.0",
        "file_page_url": "https://ccmixter.org/files/Reiswerk/71617",
        "files": [{"download_url": "https://ccmixter.org/content/Reiswerk/Just_fine.mp3", "file_rawsize": 5242880, "file_nicname": "mp3"}]
    }])";
    const auto cc = CcMixterProvider::parseTracksJson(ccJson);
    ASSERT_TRUE(cc.has_value());
    ASSERT_EQ(cc->size(), 1);
    EXPECT_EQ(cc->at(0).category, Category::Music);
    EXPECT_EQ(cc->at(0).sizeBytes, 5242880);
    EXPECT_EQ(cc->at(0).torrentDownloadUrl, QStringLiteral("https://ccmixter.org/content/Reiswerk/Just_fine.mp3"));

    const QByteArray mtSearch = R"(
        <div class="smallalbum" id="torrent370748">
          <a href="/torrents/370748.html"><h3>Behemoth - The Satanist</h3></a>
          <div class="center peersinfo"><font color="green">19</font><font color="red">2</font></div>
          Size: 4.13 GB<br/>Format: FLAC<br/>Year: 2014
        </div>)";
    const auto mt = MetalTrackerProvider::parseSearchHtml(mtSearch);
    ASSERT_TRUE(mt.has_value());
    ASSERT_EQ(mt->size(), 1);
    EXPECT_EQ(mt->at(0).seeders, 19);
    EXPECT_EQ(mt->at(0).leechers, 2);
    const auto mtDetail =
        MetalTrackerProvider::parseDetailHtml(mt->at(0), R"(<a href="/torrents/download/id/370748.html">Download</a>)");
    ASSERT_TRUE(mtDetail.has_value());
    EXPECT_EQ(mtDetail->torrentDownloadUrl,
              QStringLiteral("https://en.metal-tracker.com/torrents/download/id/370748.html"));
}

TEST(NewProvidersTest, ParsesVimmsLairHShopLibGenAndStandardEbooks) {
    const QByteArray vimmHtml = R"(
        <table class="rounded hovertable striped">
          <tr><td>GBA</td><td><a href="/vault/5564">Super Mario Advance</a></td><td><img title="USA"/></td><td>1.0</td><td>English</td></tr>
        </table>)";
    const auto vimm = VimmsLairProvider::parseSearchHtml(vimmHtml);
    ASSERT_TRUE(vimm.has_value());
    ASSERT_EQ(vimm->size(), 1);
    EXPECT_EQ(vimm->at(0).detailUrl, QStringLiteral("https://vimm.net/vault/5564"));
    EXPECT_TRUE(vimm->at(0).title.contains(QStringLiteral("GBA")));

    const QByteArray hshopHtml = R"(<a href="/t/19093"><h3 class="title">Mario Kart 7</h3><span>638.4 MiB</span></a>)";
    const auto hshop = HShopProvider::parseSearchHtml(hshopHtml);
    ASSERT_TRUE(hshop.has_value());
    ASSERT_EQ(hshop->size(), 1);
    EXPECT_GT(hshop->at(0).sizeBytes, 600LL * 1024LL * 1024LL);
    const auto hshopDetail = HShopProvider::parseDetailHtml(
        hshop->at(0), R"(<a href="https://download4.erista.me/content/19093?token=abc123">Direct Download</a>)");
    ASSERT_TRUE(hshopDetail.has_value());
    EXPECT_EQ(hshopDetail->torrentDownloadUrl,
              QStringLiteral("https://download4.erista.me/content/19093?token=abc123"));

    const QByteArray libgenHtml = R"(
        <table id="tablelibgen"><tbody><tr>
          <td><a href="edition.php?id=143673667">Dune</a></td>
          <td>Frank Herbert</td><td>Ace</td><td>1965</td><td>English</td><td>412</td>
          <td>781 kB</td><td>epub</td>
          <td><a href="/ads.php?md5=e7c75dc2964ce80c19cb69140aae8614">1</a></td>
        </tr></tbody></table>)";
    const auto lg = LibGenProvider::parseSearchHtml(libgenHtml);
    ASSERT_TRUE(lg.has_value());
    ASSERT_EQ(lg->size(), 1);
    EXPECT_EQ(lg->at(0).detailUrl, QStringLiteral("https://libgen.bz/ads.php?md5=e7c75dc2964ce80c19cb69140aae8614"));
    const auto lgDetail = LibGenProvider::parseAdsHtml(
        lg->at(0), R"(<a href="get.php?md5=e7c75dc2964ce80c19cb69140aae8614&amp;key=KEY123">GET</a>)");
    ASSERT_TRUE(lgDetail.has_value());
    EXPECT_EQ(lgDetail->torrentDownloadUrl,
              QStringLiteral("https://libgen.bz/get.php?md5=e7c75dc2964ce80c19cb69140aae8614&key=KEY123"));

    const QByteArray stdHtml = R"(
        <ol class="ebooks-list">
          <li typeof="schema:Book" about="/ebooks/mary-shelley/frankenstein">
            <a property="schema:url" href="/ebooks/mary-shelley/frankenstein"><span property="schema:name">Frankenstein</span></a>
            <p class="author"><a>Mary Shelley</a></p>
          </li>
        </ol>)";
    const auto se = StandardEbooksProvider::parseSearchHtml(stdHtml);
    ASSERT_TRUE(se.has_value());
    ASSERT_EQ(se->size(), 1);
    const auto seDetail = StandardEbooksProvider::parseDetailHtml(
        se->at(0),
        R"(<a href="/ebooks/mary-shelley/frankenstein/downloads/mary-shelley_frankenstein.epub">Compatible epub</a>)");
    ASSERT_TRUE(seDetail.has_value());
    EXPECT_EQ(
        seDetail->torrentDownloadUrl,
        QStringLiteral(
            "https://standardebooks.org/ebooks/mary-shelley/frankenstein/downloads/mary-shelley_frankenstein.epub"));
}

TEST(ProviderRegressionGuardsTest, HandlesComplexFixturesAndEdgeCases) {
    const auto torznab = TorznabProvider::parseTorznabXml(loadFixtureBytes(QStringLiteral("torznab_search.xml")),
                                                          QStringLiteral("torznab_test"), QStringLiteral("Jackett"));
    ASSERT_TRUE(torznab.has_value()) << torznab.error().toStdString();
    EXPECT_FALSE(torznab->isEmpty());

    TorrentResult byrutBase;
    byrutBase.id = QStringLiteral("byrutgame:1");
    byrutBase.title = QStringLiteral("Elden Ring");
    const TorrentResult byrut = ByrutGameProvider::parseDetailHtml(
        loadFixtureBytes(QStringLiteral("byrutgame_detail.html")), byrutBase, QStringLiteral("https://byrutgame.org"));
    EXPECT_FALSE(byrut.torrentDownloadUrl.isEmpty());

    const auto emptyTokyo =
        AnimeRssProvider::parseRssXml(QByteArray("</channel>\r\n</rss>"), QStringLiteral("tokyotosho"),
                                      QStringLiteral("TokyoTosho"), QStringLiteral("https://www.tokyotosho.info"));
    ASSERT_TRUE(emptyTokyo.has_value());
    EXPECT_TRUE(emptyTokyo->isEmpty());

    const QByteArray tdTrailingScript = R"(<?xml version="1.0"?><rss version="2.0"><channel><item>
        <title>Ubuntu 24.04 ISO</title><link>https://www.torrentdownloads.pro/torrent/1/ubuntu</link>
        <info_hash>aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa</info_hash><size>1073741824</size><seeders>50</seeders><leechers>5</leechers>
        </item></channel></rss><script>beacon()</script>)";
    const auto td = TorrentDownloadsProvider::parseRssXml(tdTrailingScript);
    ASSERT_TRUE(td.has_value());
    ASSERT_EQ(td->size(), 1);
    EXPECT_EQ(td->at(0).seeders, 50);

    SearchQuery cjkOnly;
    cjkOnly.rawQuery = QStringLiteral("\u5b66\u751f\u4f1a\u4e5f\u6709\u6d1e");
    EXPECT_TRUE(PirateBayProvider::selectSearchTerm(cjkOnly).isEmpty());
    EXPECT_FALSE(RuTorProvider::buildSearchUrl(cjkOnly).isValid());

    SearchQuery colonQuery;
    colonQuery.rawQuery = QStringLiteral("Cities:Skylines");
    const QUrl csvUrl = TorrentsCsvProvider::buildSearchUrl(colonQuery, QStringLiteral("https://torrents-csv.com"));
    ASSERT_TRUE(csvUrl.isValid());
    EXPECT_FALSE(csvUrl.toString().contains(QStringLiteral("%3A")));
    const QUrl iaUrl = InternetArchiveProvider::buildSearchUrl(colonQuery, QStringLiteral("https://archive.org"));
    ASSERT_TRUE(iaUrl.isValid());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

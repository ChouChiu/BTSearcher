// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/LimeTorrentsProvider.h"
#include "features/providers/aggregator/MegaPeerProvider.h"
#include "features/providers/aggregator/RuTorProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TheRarbgProvider.h"
#include "features/providers/aggregator/TorrentDownloadsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/AnimeToshoProvider.h"
#include "features/providers/anime/BangumiMoeProvider.h"
#include "features/providers/anime/DmhyProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/anime/SeaDexProvider.h"
#include "features/providers/anime/SubsPleaseProvider.h"
#include "features/providers/books/ArxivProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/books/MangaDexProvider.h"
#include "features/providers/books/OpenLibraryProvider.h"
#include "features/providers/books/StandardEbooksProvider.h"
#include "features/providers/books/WikisourceProvider.h"
#include "features/providers/common/WordPressPostProvider.h"
#include "features/providers/games/ByXatabProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/HShopProvider.h"
#include "features/providers/games/VimmsLairProvider.h"
#include "features/providers/music/CcMixterProvider.h"
#include "features/providers/music/NnmClubProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/software/AcademicTorrentsProvider.h"
#include "features/providers/software/DistroWatchProvider.h"
#include "features/providers/software/FDroidProvider.h"
#include "features/providers/software/FlathubProvider.h"
#include "features/providers/software/HuggingFaceDatasetsProvider.h"
#include "features/providers/software/LinuxTrackerProvider.h"
#include "features/providers/software/ZenodoProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
#include "features/providers/tv/ShowRssProvider.h"
#include "features/providers/tv/TorrentioProvider.h"
#include "features/providers/yts/YtsProvider.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QStringEncoder>
#include <QTimer>

#include <gtest/gtest.h>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

namespace {

void pumpEvents(int ms = 30) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

} // namespace

TEST(ProviderRegistryTest, RegistersSixtySixUniqueBuiltinsWithRebalancedDefaultsAndCategories) {
    ProviderRegistry registry;
    const auto builtins = registry.allProviders();
    EXPECT_EQ(builtins.size(), 66U);
    EXPECT_EQ(registry.findById(QStringLiteral("bitsearch")), nullptr);
    EXPECT_EQ(registry.findById(QStringLiteral("metaltracker")), nullptr);
    EXPECT_EQ(registry.findById(QStringLiteral("tokyotosho")), nullptr);
    EXPECT_NE(registry.findById(QStringLiteral("dodi")), nullptr);

    const char* expectedNewIds[] = {
        "linuxtracker",
        "academic_torrents",
        "distrowatch",
        "nnmclub",
        "megapeer",
        "showrss",
        "torrentio",
        "freegog",
        "steamrip",
        "vimms_lair",
        "hshop",
        "libgen",
        "standard_ebooks",
        "arxiv",
        "getcomics",
        "ccmixter",
        "dodi",
        "comicat",
        "miobt",
        "openlibrary",
        "wikisource_zh",
        "mangadex",
        "fdroid",
        "flathub",
        "zenodo",
        "huggingface_datasets",
        "publicdomaintorrents",
        "freemusicarchive",
        "opengameart",
    };
    for (const char* id : expectedNewIds) {
        EXPECT_NE(registry.findById(QString::fromLatin1(id)), nullptr) << "Missing provider: " << id;
    }

    const char* disabledAnimeIds[] = {
        "animegarden", "kisssub", "ani_rip", "anibt", "acgnx", "acgnx_global", "tsukihime", "acgrip", "miobt",
    };
    for (const char* id : disabledAnimeIds) {
        const auto p = registry.findById(QString::fromLatin1(id));
        ASSERT_NE(p, nullptr) << "Missing anime provider: " << id;
        EXPECT_FALSE(p->defaultEnabled()) << "Should be disabled by default: " << id;
        EXPECT_FALSE(p->isNsfw()) << id;
    }

    const char* coreAnimeIds[] = {
        "nyaa", "nekobt", "subsplease", "dmhy", "mikan", "bangumi_moe", "animetosho", "comicat", "seadex",
    };
    for (const char* id : coreAnimeIds) {
        const auto p = registry.findById(QString::fromLatin1(id));
        ASSERT_NE(p, nullptr) << "Missing core anime provider: " << id;
        EXPECT_TRUE(p->defaultEnabled()) << "Core anime provider should be enabled by default: " << id;
    }

    const auto sukebei = registry.findById(QStringLiteral("sukebei"));
    ASSERT_NE(sukebei, nullptr);
    EXPECT_TRUE(sukebei->isNsfw());
    EXPECT_FALSE(sukebei->defaultEnabled());

    // Specialist providers must NOT advertise Category::All
    const char* specialistIds[] = {
        "yts",
        "eztv",
        "showrss",
        "mikan",
        "seadex",
        "fitgirl",
        "dodi",
        "byrutgame",
        "byxatab",
        "gutenberg",
        "openlibrary",
        "wikisource_zh",
        "arxiv",
        "mangadex",
        "getcomics",
        "ccmixter",
        "freemusicarchive",
        "opengameart",
        "linuxtracker",
        "academic_torrents",
        "distrowatch",
        "fdroid",
        "flathub",
        "zenodo",
        "huggingface_datasets",
        "archive_org",
        "nyaa",
    };
    for (const char* id : specialistIds) {
        const auto p = registry.findById(QString::fromLatin1(id));
        ASSERT_NE(p, nullptr);
        EXPECT_FALSE(p->supportedCategories().contains(Category::All))
            << "Specialist provider should not contain Category::All: " << id;
    }

    // True general aggregators MUST advertise Category::All
    const char* aggregatorIds[] = {
        "piratebay",     "rutor", "therarbg",     "torrentdownloads", "knaben",  "torrents_csv",
        "solidtorrents", "bt4g",  "limetorrents", "megapeer",         "nnmclub",
    };
    for (const char* id : aggregatorIds) {
        const auto p = registry.findById(QString::fromLatin1(id));
        ASSERT_NE(p, nullptr);
        EXPECT_TRUE(p->supportedCategories().contains(Category::All))
            << "General aggregator should contain Category::All: " << id;
    }

    AppSettings settings;
    SiteConfig custom;
    custom.id = QStringLiteral("torznab_custom_1");
    custom.displayName = QStringLiteral("Custom Torznab");
    custom.baseUrl = QStringLiteral("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab");
    custom.isTorznab = true;
    settings.torznabSites.append(custom);

    registry.syncWithSettings(settings);
    EXPECT_NE(registry.findById(QStringLiteral("torznab_custom_1")), nullptr);
    EXPECT_EQ(registry.allProviders().size(), 67U);
}

TEST(ExpandedProvidersTest, ParsesNewOpenSourcesOffline) {
    const auto ol = OpenLibraryProvider::parseSearchJson(
        R"({"docs":[{"key":"/works/OL45883W","title":"Dune","author_name":["Frank Herbert"],"first_publish_year":1965,"ia":["dune00herb"]}]})",
        QStringLiteral("https://openlibrary.org"));
    ASSERT_TRUE(ol.has_value());
    ASSERT_EQ(ol->size(), 1);
    EXPECT_EQ(ol->at(0).category, Category::Books);
    EXPECT_FALSE(ol->at(0).torrentDownloadUrl.isEmpty());

    const auto ws = WikisourceProvider::parseSearchJson(
        R"({"query":{"search":[{"pageid":100,"title":"红楼梦","size":4096,"timestamp":"2026-01-01T00:00:00Z","snippet":"经典小说"}]}})",
        QStringLiteral("https://zh.wikisource.org"));
    ASSERT_TRUE(ws.has_value());
    ASSERT_EQ(ws->size(), 1);
    EXPECT_EQ(ws->at(0).category, Category::Books);

    const auto md = MangaDexProvider::parseSearchJson(
        R"({"data":[{"id":"64a93898-3c15-4285-b304-3f23a6d491c4","attributes":{"title":{"en":"Frieren"},"status":"ongoing"}}]})");
    ASSERT_TRUE(md.has_value());
    ASSERT_EQ(md->size(), 1);
    EXPECT_EQ(md->at(0).category, Category::Comics);

    const auto fd = FDroidProvider::parseSearchJson(
        R"({"apps":[{"name":"BiglyBT","url":"https://f-droid.org/packages/com.biglybt.android.client/","summary":"FOSS client"}]})");
    ASSERT_TRUE(fd.has_value());
    ASSERT_EQ(fd->size(), 1);
    EXPECT_EQ(fd->at(0).category, Category::Software);

    const auto fh = FlathubProvider::parseSearchJson(
        R"({"hits":[{"app_id":"org.videolan.VLC","name":"VLC","summary":"Media player","main_categories":["AudioVideo"]}]})",
        QStringLiteral("https://flathub.org"));
    ASSERT_TRUE(fh.has_value());
    ASSERT_EQ(fh->size(), 1);
    EXPECT_EQ(fh->at(0).category, Category::Software);

    const auto zn = ZenodoProvider::parseSearchJson(
        R"({"hits":{"hits":[{"id":1234,"created":"2026-01-01T00:00:00Z","metadata":{"title":"ImageNet Subset","resource_type":{"type":"dataset","title":"Dataset"}},"files":[{"size":2048,"links":{"self":"https://zenodo.org/api/files/1/data.tar"}}]}]}})");
    ASSERT_TRUE(zn.has_value());
    ASSERT_EQ(zn->size(), 1);
    EXPECT_EQ(zn->at(0).category, Category::Datasets);
    EXPECT_EQ(zn->at(0).sizeBytes, 2048);

    const auto hf = HuggingFaceDatasetsProvider::parseSearchJson(
        R"([{"id":"ylecun/mnist","downloads":100000,"lastModified":"2026-01-01T00:00:00Z"}])",
        QStringLiteral("https://huggingface.co"));
    ASSERT_TRUE(hf.has_value());
    ASSERT_EQ(hf->size(), 1);
    EXPECT_EQ(hf->at(0).category, Category::Datasets);
}

TEST(WordPressPostProviderTest, ParsesStandardBase64MagnetDirectHostsAndSkipsFitGirlUpdatesDigest) {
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

    // SteamRIP updated direct hosts (bzzhr.to & fileditchfiles.*)
    const QByteArray steamRipJson = R"([
        {
            "id": 59703,
            "date_gmt": "2026-10-08T12:00:00",
            "link": "https://steamrip.com/elden-ring-free-download/",
            "title": {"rendered": "Elden Ring Free Download"},
            "content": {"rendered": "<p>Game Size: 48.2 GB</p><a href=\"https://bzzhr.to/d/abc123\">BUZZHEAVIER</a>"},
            "excerpt": {"rendered": "<p>Action RPG</p>"}
        },
        {
            "id": 59704,
            "date_gmt": "2026-10-09T12:00:00",
            "link": "https://steamrip.com/hollow-knight-free-download/",
            "title": {"rendered": "Hollow Knight Free Download"},
            "content": {"rendered": "<p>Game Size: 9.1 GB</p><a href=\"https://fileditchfiles.me/file.zip\">FILEDITCH</a>"},
            "excerpt": {"rendered": "<p>Metroidvania</p>"}
        }
    ])";
    const auto rip = WordPressPostProvider::parseWpPostsJson(WordPressPostProvider::steamRipSpec(), steamRipJson,
                                                             QStringLiteral("https://steamrip.com"));
    ASSERT_TRUE(rip.has_value());
    ASSERT_EQ(rip->size(), 2);
    EXPECT_TRUE(rip->at(0).isDirectDownload);
    EXPECT_EQ(rip->at(0).torrentDownloadUrl, QStringLiteral("https://bzzhr.to/d/abc123"));
    EXPECT_EQ(rip->at(1).torrentDownloadUrl, QStringLiteral("https://fileditchfiles.me/file.zip"));

    // GetComics updated direct hosts (/dls/, vikingfile.com, 1024terabox.com)
    const QByteArray getComicsJson = R"([
        {
            "id": 101,
            "date_gmt": "2026-11-01T10:00:00",
            "link": "https://getcomics.org/dc/batman-1/",
            "title": {"rendered": "Batman #1"},
            "content": {"rendered": "<p>Size: 42 MB</p><a href=\"https://getcomics.org/dls/xyz\">Download</a>"},
            "excerpt": {"rendered": "<p>Comic</p>"}
        },
        {
            "id": 102,
            "date_gmt": "2026-11-02T10:00:00",
            "link": "https://getcomics.org/marvel/xmen-1/",
            "title": {"rendered": "X-Men #1"},
            "content": {"rendered": "<a href=\"https://vikingfile.com/f/abc\">Viking</a>"},
            "excerpt": {"rendered": ""}
        },
        {
            "id": 103,
            "date_gmt": "2026-11-03T10:00:00",
            "link": "https://getcomics.org/indie/saga-1/",
            "title": {"rendered": "Saga #1"},
            "content": {"rendered": "<a href=\"https://1024terabox.com/s/def\">TeraBox</a>"},
            "excerpt": {"rendered": ""}
        }
    ])";
    const auto gc = WordPressPostProvider::parseWpPostsJson(WordPressPostProvider::getComicsSpec(), getComicsJson,
                                                            QStringLiteral("https://getcomics.org"));
    ASSERT_TRUE(gc.has_value());
    ASSERT_EQ(gc->size(), 3);
    EXPECT_EQ(gc->at(0).torrentDownloadUrl, QStringLiteral("https://getcomics.org/dls/xyz"));
    EXPECT_EQ(gc->at(1).torrentDownloadUrl, QStringLiteral("https://vikingfile.com/f/abc"));
    EXPECT_EQ(gc->at(2).torrentDownloadUrl, QStringLiteral("https://1024terabox.com/s/def"));

    // FitGirl filters out 0-magnet "Updates Digest" posts while keeping real game repacks
    const QByteArray fitGirlJson = R"([
        {
            "id": 9001,
            "date_gmt": "2026-12-01T00:00:00",
            "link": "https://fitgirl-repacks.site/updates-digest-for-november/",
            "title": {"rendered": "Updates Digest for November 2026"},
            "content": {"rendered": "<p>List of patch links without magnets</p>"},
            "excerpt": {"rendered": "<p>Digest</p>"}
        },
        {
            "id": 9002,
            "date_gmt": "2026-12-02T00:00:00",
            "link": "https://fitgirl-repacks.site/cyberpunk-2077/",
            "title": {"rendered": "Cyberpunk 2077 v2.2"},
            "content": {"rendered": "<p>Repack Size: from 55.4 GB</p><a href=\"magnet:?xt=urn:btih:1111111111111111111111111111111111111111&amp;dn=CP2077\">magnet</a>"},
            "excerpt": {"rendered": "<p>RPG</p>"}
        }
    ])";
    const auto fg = WordPressPostProvider::parseWpPostsJson(WordPressPostProvider::fitGirlSpec(), fitGirlJson,
                                                            QStringLiteral("https://fitgirl-repacks.site"));
    ASSERT_TRUE(fg.has_value());
    ASSERT_EQ(fg->size(), 1);
    EXPECT_EQ(fg->at(0).title, QStringLiteral("Cyberpunk 2077 v2.2"));
    EXPECT_EQ(fg->at(0).infoHash, QStringLiteral("1111111111111111111111111111111111111111"));
}

TEST(NewProvidersTest, ParsesTorrentioArxivAndCcMixter) {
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

TEST(FixedProvidersTest, LimeTorrentsByXatabBitSearchAndInternetArchiveEtree) {
    // 1. LimeTorrents: limetorrents.fun default + trailing <script> truncation
    LimeTorrentsProvider lime;
    EXPECT_EQ(lime.defaultBaseUrl(), QStringLiteral("https://www.limetorrents.fun"));
    const QByteArray limeTrailingScript = R"(<?xml version="1.0" encoding="utf-8"?>
        <rss version="2.0"><channel><item>
          <title>Debian 12.8 AMD64 ISO</title>
          <link>https://www.limetorrents.fun/Debian-12-8-torrent-12345.html</link>
          <category>Applications</category>
          <pubDate>Sun, 27 Dec 2026 08:00:00 +0000</pubDate>
          <size>671088640</size>
          <description>Seeds: 84 , Leechers 9</description>
          <enclosure url="https://itorrents.org/torrent/ABCDEF0123456789ABCDEF0123456789ABCDEF01.torrent" type="application/x-bittorrent" />
        </item></channel></rss><script defer src="https://static.cloudflareinsights.com/beacon.min.js"></script>)";
    const auto limeRes = LimeTorrentsProvider::parseRssXml(limeTrailingScript);
    ASSERT_TRUE(limeRes.has_value()) << limeRes.error().toStdString();
    ASSERT_EQ(limeRes->size(), 1);
    EXPECT_EQ(limeRes->at(0).infoHash, QStringLiteral("abcdef0123456789abcdef0123456789abcdef01"));
    EXPECT_EQ(limeRes->at(0).seeders, 84);
    EXPECT_EQ(limeRes->at(0).leechers, 9);
    EXPECT_EQ(limeRes->at(0).sizeBytes, 671088640);

    // 2. SolidTorrents / BitSearch: bitsearch.eu default + /torrent/<id> detail URL
    SolidTorrentsProvider solid;
    EXPECT_EQ(solid.defaultBaseUrl(), QStringLiteral("https://bitsearch.eu"));
    const QByteArray bitsearchJson = R"({
        "success": true,
        "results": [{
            "id": "68131baea48761f7a5a37bd9",
            "infohash": "611F70899D4E1D6A9C39CFC925F103DFEF630328",
            "title": "ubuntu-24.04.2-desktop-amd64.iso",
            "size": 6343219200,
            "category": 5,
            "seeders": 165,
            "leechers": 311,
            "verified": true,
            "updatedAt": "2026-11-12T09:04:09.453Z"
        }]
    })";
    const auto bsRes = SolidTorrentsProvider::parseSearchJson(bitsearchJson);
    ASSERT_TRUE(bsRes.has_value()) << bsRes.error().toStdString();
    ASSERT_EQ(bsRes->size(), 1);
    EXPECT_EQ(bsRes->at(0).detailUrl, QStringLiteral("https://bitsearch.eu/torrent/68131baea48761f7a5a37bd9"));
    EXPECT_EQ(bsRes->at(0).infoHash, QStringLiteral("611f70899d4e1d6a9c39cfc925f103dfef630328"));
    EXPECT_EQ(bsRes->at(0).seeders, 165);
    EXPECT_TRUE(bsRes->at(0).extraTags.contains(QStringLiteral("Verified")));

    // 3. ByXatab redesigned grid-item HTML + detail size/download
    const QByteArray byxSearchHtml = R"(
        <div class="byxs__items d-grid-items">
          <a href="/games/decepticon/witcher-3-3213" class="item grid-item">
            <div class="item__img">
              <img src="/uploads/posts/2026-11/thumbs/witcher3.jpg" alt="The Witcher 3">
              <div class="item__meta"><span>Decepticon</span><span>44.6 GB</span></div>
              <div class="item__meta3">2015-2026</div>
            </div>
            <div class="item__title">The Witcher 3: Wild Hunt v5.01c</div>
            <div class="item__data">10 ноя 2026</div>
          </a>
        </div>)";
    const auto byxRes = ByXatabProvider::parseSearchHtml(byxSearchHtml);
    ASSERT_TRUE(byxRes.has_value()) << byxRes.error().toStdString();
    ASSERT_EQ(byxRes->size(), 1);
    EXPECT_EQ(byxRes->at(0).title, QStringLiteral("The Witcher 3: Wild Hunt v5.01c"));
    EXPECT_EQ(byxRes->at(0).detailUrl, QStringLiteral("https://byxatab.com/games/decepticon/witcher-3-3213"));
    EXPECT_EQ(byxRes->at(0).posterUrl, QStringLiteral("https://byxatab.com/uploads/posts/2026-11/thumbs/witcher3.jpg"));
    EXPECT_GT(byxRes->at(0).sizeBytes, 40LL * 1024LL * 1024LL * 1024LL);
    EXPECT_TRUE(byxRes->at(0).extraTags.contains(QStringLiteral("Decepticon")));

    TorrentResult byxNoSize = byxRes->at(0);
    byxNoSize.sizeBytes = -1;
    const QByteArray byxDetailHtml = R"(
        <div class="item__meta"><span>44.6 gb</span></div>
        <a href="/index.php?do=download&amp;id=20413">Скачать торрент</a>
        <span>Размер: 228.18 Kb</span>)";
    const auto byxDetail = ByXatabProvider::parseDetailHtml(byxNoSize, byxDetailHtml);
    ASSERT_TRUE(byxDetail.has_value());
    EXPECT_EQ(byxDetail->torrentDownloadUrl, QStringLiteral("https://byxatab.com/index.php?do=download&id=20413"));
    EXPECT_GT(byxDetail->sizeBytes, 40LL * 1024LL * 1024LL * 1024LL);

    // 4. InternetArchive Music query includes etree + parses etree items as Category::Music
    SearchQuery musicQuery;
    musicQuery.rawQuery = QStringLiteral("Grateful Dead");
    musicQuery.category = Category::Music;
    const QUrl iaMusicUrl = InternetArchiveProvider::buildSearchUrl(musicQuery);
    ASSERT_TRUE(iaMusicUrl.isValid());
    EXPECT_TRUE(QUrl::fromPercentEncoding(iaMusicUrl.query().toUtf8())
                    .contains(QStringLiteral("(mediatype:audio OR mediatype:etree)")));

    const QByteArray iaJson = R"({
        "response": {
            "docs": [{
                "identifier": "gd1977-05-08.flac16",
                "title": "Grateful Dead Live at Barton Hall 1977-05-08",
                "creator": "Grateful Dead",
                "mediatype": "etree",
                "item_size": 1073741824,
                "date": "1977-05-08T00:00:00Z",
                "avg_rating": 4.9
            }]
        }
    })";
    const auto iaRes = InternetArchiveProvider::parseSearchJson(iaJson);
    ASSERT_TRUE(iaRes.has_value()) << iaRes.error().toStdString();
    ASSERT_EQ(iaRes->size(), 1);
    EXPECT_EQ(iaRes->at(0).category, Category::Music);
    EXPECT_EQ(iaRes->at(0).sizeBytes, 1073741824);
    EXPECT_NEAR(iaRes->at(0).rating, 9.8, 0.01);
}

TEST(PreviouslyUntestedProvidersTest, ParsesFlagshipProvidersOffline) {
    // 1. Nyaa
    const QByteArray nyaaXml = R"(<?xml version="1.0" encoding="UTF-8"?>
        <rss version="2.0" xmlns:nyaa="https://nyaa.si/xmlns/nyaa"><channel><item>
          <title>[SubsPlease] Frieren - 01 (1080p) [ABC12345].mkv</title>
          <link>https://nyaa.si/download/1723456.torrent</link>
          <guid isPermaLink="true">https://nyaa.si/view/1723456</guid>
          <pubDate>Fri, 29 Sep 2023 15:00:00 -0000</pubDate>
          <nyaa:seeders>320</nyaa:seeders><nyaa:leechers>18</nyaa:leechers>
          <nyaa:infoHash>0123456789abcdef0123456789abcdef01234567</nyaa:infoHash>
          <nyaa:categoryId>1_2</nyaa:categoryId><nyaa:category>Anime - English-translated</nyaa:category>
          <nyaa:size>1.4 GiB</nyaa:size>
        </item></channel></rss>)";
    const auto nyaa = NyaaProvider::parseRssXml(nyaaXml, QStringLiteral("https://nyaa.si"));
    ASSERT_TRUE(nyaa.has_value()) << nyaa.error().toStdString();
    ASSERT_EQ(nyaa->size(), 1);
    EXPECT_EQ(nyaa->at(0).seeders, 320);
    EXPECT_EQ(nyaa->at(0).category, Category::Anime);
    EXPECT_EQ(nyaa->at(0).infoHash, QStringLiteral("0123456789abcdef0123456789abcdef01234567"));

    // 2. YTS
    const QByteArray ytsJson = R"json({
        "status": "ok",
        "data": {
            "movies": [{
                "id": 99,
                "title_long": "The Matrix (1999)",
                "imdb_code": "tt0133093",
                "rating": 8.7,
                "url": "https://yts.lt/movies/the-matrix-1999",
                "torrents": [{
                    "url": "https://yts.lt/torrent/download/AAAA",
                    "hash": "AABBCCDDEEFF00112233445566778899AABBCCDD",
                    "quality": "1080p",
                    "type": "bluray",
                    "video_codec": "x265",
                    "seeds": 512,
                    "peers": 42,
                    "size_bytes": 2147483648,
                    "date_uploaded_unix": 1700000000
                }]
            }]
        }
    })json";
    const auto yts = YtsProvider::parseSearchJson(ytsJson, QStringLiteral("https://movies-api.accel.li"));
    ASSERT_TRUE(yts.has_value()) << yts.error().toStdString();
    ASSERT_EQ(yts->size(), 1);
    EXPECT_EQ(yts->at(0).imdbId, QStringLiteral("tt0133093"));
    EXPECT_EQ(yts->at(0).seeders, 512);
    EXPECT_DOUBLE_EQ(yts->at(0).rating, 8.7);

    // 3. EZTV (API JSON + HTML)
    const QByteArray eztvJson = R"({
        "torrents": [{
            "id": 555,
            "hash": "fedcba9876543210fedcba9876543210fedcba98",
            "title": "Breaking.Bad.S01E01.1080p.BluRay.x264",
            "imdb_id": "0903747",
            "seeds": 90,
            "peers": 12,
            "size_bytes": "1500000000",
            "date_released_unix": 1700000000
        }]
    })";
    const auto eztv = EztvProvider::parseApiJson(eztvJson, QStringLiteral("https://eztvx.to"));
    ASSERT_TRUE(eztv.has_value()) << eztv.error().toStdString();
    ASSERT_EQ(eztv->size(), 1);
    EXPECT_EQ(eztv->at(0).imdbId, QStringLiteral("tt0903747"));
    EXPECT_EQ(eztv->at(0).seeders, 90);

    // 4. Mikan
    const QByteArray mikanXml = R"(<?xml version="1.0" encoding="utf-8"?>
        <rss version="2.0"><channel><item>
          <title>[LoliHouse] Frieren - 01 [WebRip 1080p]</title>
          <link>https://mikanani.me/Home/Episode/1234567890abcdef1234567890abcdef12345678</link>
          <torrent><contentLength>987654321</contentLength><pubDate>2026-10-01T12:00:00</pubDate></torrent>
          <enclosure type="application/x-bittorrent" length="987654321" url="/Download/20261001/1234567890abcdef1234567890abcdef12345678.torrent"/>
        </item></channel></rss>)";
    const auto mikan = MikanProvider::parseRssXml(mikanXml, QStringLiteral("https://mikanani.me"));
    ASSERT_TRUE(mikan.has_value()) << mikan.error().toStdString();
    ASSERT_EQ(mikan->size(), 1);
    EXPECT_EQ(mikan->at(0).infoHash, QStringLiteral("1234567890abcdef1234567890abcdef12345678"));
    EXPECT_EQ(mikan->at(0).sizeBytes, 987654321);

    // 5. DMHY
    const QByteArray dmhyHtml = R"(
        <table id="topic_list"><tbody><tr>
          <td>2026/10/05 21:30</td>
          <td>動畫</td>
          <td><span class="tag">ANi</span><a href="/topics/view/123_frieren.html">葬送的芙莉蓮 - 01 [1080P]</a></td>
          <td><a href="magnet:?xt=urn:btih:2222222222222222222222222222222222222222">Magnet</a></td>
          <td>520.5MB</td><td>85</td><td>14</td><td>200</td><td>uploader1</td>
        </tr></tbody></table>)";
    const auto dmhy = DmhyProvider::parseSearchHtml(dmhyHtml);
    ASSERT_TRUE(dmhy.has_value()) << dmhy.error().toStdString();
    ASSERT_EQ(dmhy->size(), 1);
    EXPECT_EQ(dmhy->at(0).seeders, 85);
    EXPECT_EQ(dmhy->at(0).releaseGroup, QStringLiteral("ANi"));
    EXPECT_EQ(dmhy->at(0).infoHash, QStringLiteral("2222222222222222222222222222222222222222"));

    // 6. Knaben
    const QByteArray knabenJson = R"({
        "hits": [{
            "id": "k1",
            "title": "Dune.Part.Two.2024.2160p.BluRay",
            "hash": "3333333333333333333333333333333333333333",
            "bytes": 16106127360,
            "seeders": 410,
            "peers": 65,
            "categoryId": [2000000],
            "cachedOrigin": "TPB",
            "date": "2026-05-01T00:00:00Z"
        }]
    })";
    const auto knaben = KnabenProvider::parseSearchJson(knabenJson);
    ASSERT_TRUE(knaben.has_value()) << knaben.error().toStdString();
    ASSERT_EQ(knaben->size(), 1);
    EXPECT_EQ(knaben->at(0).category, Category::TV);
    EXPECT_EQ(knaben->at(0).seeders, 410);
    EXPECT_TRUE(knaben->at(0).extraTags.contains(QStringLiteral("TPB")));

    // 7. AnimeTosho
    const QByteArray toshoHtml = R"(
        <div class="home_list_entry">
          <div class="date" title="Date/time submitted: 01/10/2026 12:30">Oct 1</div>
          <div class="size" title="Total file size: 1,500,000,000 bytes">1.40 GB</div>
          <div class="link"><a href="/view/frieren-01.n12345">[Judas] Frieren - 01</a></div>
          <div class="links">
            <a href="magnet:?xt=urn:btih:4444444444444444444444444444444444444444">Magnet</a>
            <a class="dllink" href="/storage/torrent/frieren.torrent">Torrent</a>
            <span title="Seeders: 77 / Leechers: 8">77/8</span>
          </div>
        </div>)";
    const auto tosho = AnimeToshoProvider::parseSearchHtml(toshoHtml);
    ASSERT_TRUE(tosho.has_value()) << tosho.error().toStdString();
    ASSERT_EQ(tosho->size(), 1);
    EXPECT_EQ(tosho->at(0).sizeBytes, 1500000000);
    EXPECT_EQ(tosho->at(0).seeders, 77);
    EXPECT_EQ(tosho->at(0).leechers, 8);

    // 8. SubsPlease
    const QByteArray subsPleaseJson = R"({
        "Frieren - 01": {
            "show": "Frieren",
            "episode": "01",
            "page": "frieren",
            "release_date": "Fri, 29 Sep 2023 15:00:00 +0000",
            "downloads": [{
                "res": "1080",
                "magnet": "magnet:?xt=urn:btih:5555555555555555555555555555555555555555&xl=1450000000"
            }]
        }
    })";
    const auto sp = SubsPleaseProvider::parseSearchJson(subsPleaseJson);
    ASSERT_TRUE(sp.has_value()) << sp.error().toStdString();
    ASSERT_EQ(sp->size(), 1);
    EXPECT_EQ(sp->at(0).sizeBytes, 1450000000);
    EXPECT_EQ(sp->at(0).releaseGroup, QStringLiteral("SubsPlease"));

    // 9. SeaDex
    SeaDexProvider seadex;
    EXPECT_EQ(seadex.defaultBaseUrl(), QStringLiteral("https://seadex.moe"));
    const QByteArray seadexJson = R"({
        "items": [{
            "alID": "154587",
            "expand": {
                "trs": [{
                    "id": "rec1",
                    "infoHash": "6666666666666666666666666666666666666666",
                    "releaseGroup": "Vodes",
                    "tracker": "Nyaa",
                    "isBest": true,
                    "dualAudio": true,
                    "files": [{"name": "Frieren.S01E01.1080p.BluRay.mkv", "length": 2000000000}]
                }]
            }
        }]
    })";
    const auto sd = SeaDexProvider::parseRecordsJson(seadexJson);
    ASSERT_TRUE(sd.has_value()) << sd.error().toStdString();
    ASSERT_EQ(sd->size(), 1);
    EXPECT_EQ(sd->at(0).anilistId, QStringLiteral("154587"));
    EXPECT_TRUE(sd->at(0).extraTags.contains(QStringLiteral("SeaDex Best")));
    EXPECT_TRUE(sd->at(0).extraTags.contains(QStringLiteral("Dual Audio")));

    // 10. Bangumi.moe
    const QByteArray bgmMoeJson = R"({
        "torrents": [{
            "_id": "bgm123",
            "title": "[Sakurato] Frieren [01][1080p]",
            "infoHash": "7777777777777777777777777777777777777777",
            "size": "1.2 GB",
            "seeders": 44,
            "leechers": 6,
            "category_tag_id": "549ef207fe682f7549f1ea90",
            "team": {"name": "Sakurato"}
        }]
    })";
    const auto bgm = BangumiMoeProvider::parseSearchJson(bgmMoeJson);
    ASSERT_TRUE(bgm.has_value()) << bgm.error().toStdString();
    ASSERT_EQ(bgm->size(), 1);
    EXPECT_EQ(bgm->at(0).seeders, 44);
    EXPECT_EQ(bgm->at(0).releaseGroup, QStringLiteral("Sakurato"));
}

TEST(SixNewPureBtProvidersTest, ParsesAllSixNewProvidersAndMockHttpFlows) {
    // 1. LinuxTracker
    const QByteArray ltHtml = R"(
        <table class="torrent-table"><tbody>
          <tr>
            <td class="torrent-name-cell">
              <a class="torrent-name" href="/torrents/dafc8c076ca2f3ed376eeae7c76a0d6be2415c45/">ubuntu-26.04-desktop-amd64.iso</a>
            </td>
            <td><span class="category-badge">Ubuntu</span></td>
            <td class="muted-cell">Oct 25, 2026</td>
            <td class="numeric muted-cell">6.1 GB</td>
            <td class="numeric seeds"><strong>8</strong><small>+1284 ext</small></td>
            <td class="numeric leeches"><strong>2</strong><small>+20 ext</small></td>
          </tr>
        </tbody></table>)";
    const auto lt = LinuxTrackerProvider::parseSearchHtml(ltHtml);
    ASSERT_TRUE(lt.has_value()) << lt.error().toStdString();
    ASSERT_EQ(lt->size(), 1);
    EXPECT_EQ(lt->at(0).infoHash, QStringLiteral("dafc8c076ca2f3ed376eeae7c76a0d6be2415c45"));
    EXPECT_EQ(lt->at(0).torrentDownloadUrl,
              QStringLiteral("https://linuxtracker.org/torrents/dafc8c076ca2f3ed376eeae7c76a0d6be2415c45/download/"));
    EXPECT_EQ(lt->at(0).seeders, 1292);
    EXPECT_EQ(lt->at(0).leechers, 22);
    EXPECT_EQ(lt->at(0).category, Category::Software);

    // 2. Academic Torrents (XML parsing + filtering + MockTransport caching)
    const QByteArray atXml = R"(<?xml version="1.0" encoding="UTF-8"?>
        <rss version="2.0"><channel>
          <item>
            <title>ImageNet 2012 Validation Dataset</title>
            <category>Dataset</category>
            <infohash>7a9f1ed33081c421d2afd490c4ca4dbebe817ac1</infohash>
            <link>https://academictorrents.com/details/7a9f1ed33081c421d2afd490c4ca4dbebe817ac1</link>
            <description>Computer vision benchmark dataset</description>
            <size>6744924160</size>
          </item>
          <item>
            <title>Introduction to Probability Textbook</title>
            <category>Course</category>
            <infohash>23466f8136d6303fba26c9268e7a4c9b2665925f</infohash>
            <link>https://academictorrents.com/details/23466f8136d6303fba26c9268e7a4c9b2665925f</link>
            <description>Open mathematics textbook</description>
            <size>2993135</size>
          </item>
        </channel></rss>)";
    const auto atParsed = AcademicTorrentsProvider::parseDatabaseXml(atXml);
    ASSERT_TRUE(atParsed.has_value()) << atParsed.error().toStdString();
    ASSERT_EQ(atParsed->size(), 2);
    EXPECT_EQ(atParsed->at(0).category, Category::Datasets);
    EXPECT_EQ(atParsed->at(1).category, Category::Books);

    {
        HttpClient http;
        int fetchCount = 0;
        http.setMockTransport([&](const QUrl& url, const RequestOptions&) -> std::optional<HttpResponse> {
            if (url.toString().endsWith(QStringLiteral("/database.xml"))) {
                ++fetchCount;
                HttpResponse r;
                r.statusCode = 200;
                r.body = atXml;
                return r;
            }
            return std::nullopt;
        });

        AcademicTorrentsProvider provider;
        SiteConfig cfg;
        cfg.id = provider.id();
        cfg.defaultBaseUrl = QStringLiteral("https://mock-academic.test");

        SearchQuery q1;
        q1.rawQuery = QStringLiteral("imagenet");
        q1.category = Category::Datasets;
        QObject ctx;
        int got1 = -1;
        provider.search(q1, cfg, http, &ctx, [&](std::expected<QList<TorrentResult>, QString> res) {
            ASSERT_TRUE(res.has_value());
            got1 = static_cast<int>(res->size());
        });
        pumpEvents();
        EXPECT_EQ(got1, 1);
        EXPECT_EQ(fetchCount, 1);

        // Second search hits in-memory TTL cache without another HTTP request!
        SearchQuery q2;
        q2.rawQuery = QStringLiteral("probability");
        q2.category = Category::Books;
        int got2 = -1;
        provider.search(q2, cfg, http, &ctx, [&](std::expected<QList<TorrentResult>, QString> res) {
            ASSERT_TRUE(res.has_value());
            got2 = static_cast<int>(res->size());
        });
        pumpEvents();
        EXPECT_EQ(got2, 1);
        EXPECT_EQ(fetchCount, 1);
    }

    // 3. DistroWatch
    const QByteArray dwXml = R"(<?xml version="1.0" encoding="UTF-8"?>
        <rss version="2.0"><channel>
          <item>
            <title>MX-25.4_KDE_x64.iso.torrent</title>
            <link>https://distrowatch.com/dwres/torrents/MX-25.4_KDE_x64.iso.torrent</link>
            <pubDate>Sun, 27 Dec 2026 03:58:00 +0000</pubDate>
          </item>
          <item>
            <title>finnix-252.iso.torrent</title>
            <link>https://distrowatch.com/dwres/torrents/finnix-252.iso.torrent</link>
            <pubDate>Sun, 27 Dec 2026 03:58:00 +0000</pubDate>
          </item>
        </channel></rss>)";
    const auto dwParsed = DistroWatchProvider::parseRssXml(dwXml);
    ASSERT_TRUE(dwParsed.has_value()) << dwParsed.error().toStdString();
    ASSERT_EQ(dwParsed->size(), 2);
    EXPECT_EQ(dwParsed->at(0).title, QStringLiteral("MX-25.4_KDE_x64.iso"));
    SearchQuery dwQuery;
    dwQuery.rawQuery = QStringLiteral("MX KDE");
    const auto dwFiltered = DistroWatchProvider::filterByQuery(*dwParsed, dwQuery);
    ASSERT_EQ(dwFiltered.size(), 1);

    // 4. NNM-Club (cp1251 decoding + detail magnet resolution)
    QStringEncoder cp1251("windows-1251");
    const QString nnmUnicodeHtml = QStringLiteral(R"(
        <html><head><meta http-equiv="Content-Type" content="text/html; charset=windows-1251"></head><body>
        <table><tr class="prow1">
          <td></td>
          <td><a class="gen" href="tracker.php?f=681&amp;nm=flac">Музыка Lossless</a></td>
          <td class="genmed"><a href="viewtopic.php?t=1907241"><b>Pink Floyd - Animals (1977) [FLAC]</b></a></td>
          <td>Lion</td>
          <td><a href="download.php?id=1444574">DL</a></td>
          <td class="gensmall"><u>1413413549</u> 1.32 GB</td>
          <td class="seedmed"><b>27</b></td>
          <td class="leechmed"><b>3</b></td>
          <td>0</td>
          <td class="gensmall"><u>1798383111</u> 27-12-2026</td>
        </tr></table></body></html>)");
    const QByteArray nnmBytes = cp1251.isValid() ? QByteArray(cp1251.encode(nnmUnicodeHtml)) : nnmUnicodeHtml.toUtf8();
    const auto nnm = NnmClubProvider::parseSearchHtml(nnmBytes);
    ASSERT_TRUE(nnm.has_value()) << nnm.error().toStdString();
    ASSERT_EQ(nnm->size(), 1);
    EXPECT_EQ(nnm->at(0).category, Category::Music);
    EXPECT_EQ(nnm->at(0).sizeBytes, 1413413549);
    EXPECT_EQ(nnm->at(0).seeders, 27);
    EXPECT_EQ(nnm->at(0).leechers, 3);
    EXPECT_EQ(nnm->at(0).detailUrl, QStringLiteral("https://nnmclub.to/forum/viewtopic.php?t=1907241"));
    EXPECT_TRUE(nnm->at(0).torrentDownloadUrl.isEmpty()); // download.php requires login; magnet comes from detail

    const auto nnmDetail = NnmClubProvider::parseDetailHtml(
        nnm->at(0), R"(<a href="magnet:?xt=urn:btih:6AEE93E74C00177568ED3705E1967BE5A5F7EF43">Magnet</a>)");
    ASSERT_TRUE(nnmDetail.has_value());
    EXPECT_EQ(nnmDetail->infoHash, QStringLiteral("6aee93e74c00177568ed3705e1967be5a5f7ef43"));

    // 5. MegaPeer (cp1251 decoding + direct /download/<id> + detail magnet)
    const QString mpUnicodeHtml = QStringLiteral(R"(
        <html><head><meta charset="windows-1251"></head><body>
        <table><tr class="table_fon">
          <td>1 Окт 26</td>
          <td colspan="2">
            <a href="/download/214120">D</a>
            <a href="/torrent/214120/dune-awakening" class="url">Dune: Awakening [RePack] (2025) PC</a>
          </td>
          <td align="right">22.53 GB</td>
          <td align="center"><font color="#008000">377</font> <font color="#8b0000">53</font></td>
        </tr></table></body></html>)");
    const QByteArray mpBytes = cp1251.isValid() ? QByteArray(cp1251.encode(mpUnicodeHtml)) : mpUnicodeHtml.toUtf8();
    const auto mp = MegaPeerProvider::parseSearchHtml(mpBytes);
    ASSERT_TRUE(mp.has_value()) << mp.error().toStdString();
    ASSERT_EQ(mp->size(), 1);
    EXPECT_EQ(mp->at(0).torrentDownloadUrl, QStringLiteral("https://megapeer.vip/download/214120"));
    EXPECT_EQ(mp->at(0).detailUrl, QStringLiteral("https://megapeer.vip/torrent/214120/dune-awakening"));
    EXPECT_EQ(mp->at(0).seeders, 377);
    EXPECT_EQ(mp->at(0).leechers, 53);
    EXPECT_EQ(mp->at(0).category, Category::Games);
    const auto mpDetail = MegaPeerProvider::parseDetailHtml(
        mp->at(0), R"(<a href="magnet:?xt=urn:btih:065d6bd87c6e99de4d60b412db512732bd3edac2&amp;dn=dune">Magnet</a>)");
    ASSERT_TRUE(mpDetail.has_value());
    EXPECT_EQ(mpDetail->infoHash, QStringLiteral("065d6bd87c6e99de4d60b412db512732bd3edac2"));

    // 6. showRSS (index parsing, show matching, RSS magnet parsing, and 2-step MockTransport search)
    const QByteArray browseHtml = R"(
        <select name="show" id="showselector">
          <option value="all">View all shows</option>
          <option value="478">11.22.63</option>
          <option value="284">12 Monkeys</option>
          <option value="1635">1899</option>
        </select>)";
    const QByteArray showFeedXml = R"(<?xml version="1.0" encoding="UTF-8"?>
        <rss version="2.0" xmlns:tv="https://showrss.info"><channel><item>
          <title>12 Monkeys 1x01 1080p</title>
          <link>magnet:?xt=urn:btih:8888888888888888888888888888888888888888&amp;dn=12+Monkeys+S01E01</link>
          <pubDate>Mon, 02 Feb 2026 08:26:02 +0000</pubDate>
          <tv:show_id>284</tv:show_id>
          <tv:show_name>12 Monkeys</tv:show_name>
          <tv:raw_title>12.Monkeys.S01E01.1080p.WEB-DL.H264</tv:raw_title>
        </item></channel></rss>)";
    {
        HttpClient http;
        int browseFetches = 0;
        http.setMockTransport([&](const QUrl& url, const RequestOptions&) -> std::optional<HttpResponse> {
            HttpResponse r;
            r.statusCode = 200;
            if (url.path() == QLatin1String("/browse")) {
                ++browseFetches;
                r.body = browseHtml;
                return r;
            }
            if (url.path() == QLatin1String("/show/284.rss")) {
                r.body = showFeedXml;
                return r;
            }
            return std::nullopt;
        });

        ShowRssProvider showRss;
        SiteConfig cfg;
        cfg.id = showRss.id();
        cfg.defaultBaseUrl = QStringLiteral("https://mock-showrss.test");

        SearchQuery q;
        q.rawQuery = QStringLiteral("12 Monkeys S01E01");
        q.category = Category::TV;
        QObject ctx;
        QList<TorrentResult> received;
        showRss.search(q, cfg, http, &ctx, [&](std::expected<QList<TorrentResult>, QString> res) {
            ASSERT_TRUE(res.has_value()) << res.error().toStdString();
            received = *res;
        });
        pumpEvents();
        ASSERT_EQ(received.size(), 1);
        EXPECT_EQ(received.at(0).title, QStringLiteral("12.Monkeys.S01E01.1080p.WEB-DL.H264"));
        EXPECT_EQ(received.at(0).infoHash, QStringLiteral("8888888888888888888888888888888888888888"));
        EXPECT_EQ(received.at(0).detailUrl, QStringLiteral("https://mock-showrss.test/browse/284"));
        EXPECT_EQ(browseFetches, 1);
    }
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

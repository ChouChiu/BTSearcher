// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/search/SearchOrchestrator.h"
#include "features/search/SubtitleGroupTreeModel.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentSortComparator.h"
#include "features/search/TorrentTableModel.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>

#include <gtest/gtest.h>

using namespace btsearcher;

namespace {

TorrentResult makeResult(const QString& id, const QString& title, const QString& providerId,
                         const QString& providerName, Category category, qint64 sizeBytes, int seeders,
                         qint64 epochSecs, double rating, const QString& version, int videoScore, int audioScore) {
    TorrentResult r;
    r.id = id;
    r.title = title;
    r.providerId = providerId;
    r.providerName = providerName;
    r.category = category;
    r.sizeBytes = sizeBytes;
    r.seeders = seeders;
    if (epochSecs > 0) {
        r.uploadTime = QDateTime::fromSecsSinceEpoch(epochSecs, QTimeZone(0));
    }
    r.rating = rating;
    r.version = version;
    r.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(version);
    r.videoQualityScore = videoScore;
    r.audioQualityScore = audioScore;
    return r;
}

QStringList orderedIds(const TorrentProxyModel& proxy) {
    QStringList ids;
    ids.reserve(proxy.rowCount());
    for (int row = 0; row < proxy.rowCount(); ++row) {
        const auto var = proxy.data(proxy.index(row, 0), TorrentTableModel::ResultRole);
        ids.append(var.value<TorrentResult>().id);
    }
    return ids;
}

class TorrentProxyModelTest : public ::testing::Test {
protected:
    void SetUp() override {
        model.appendResults({
            makeResult(QStringLiteral("A"), QStringLiteral("Charlie Film 2160p REMUX"), QStringLiteral("yts"),
                       QStringLiteral("YTS"), Category::MoviesTV, 40LL * 1024LL * 1024LL * 1024LL, 150, 1710000000LL,
                       8.8, QStringLiteral("v1.10"), 4480, 5200),
            makeResult(QStringLiteral("B"), QStringLiteral("Alpha Film 1080p BluRay"), QStringLiteral("piratebay"),
                       QStringLiteral("The Pirate Bay"), Category::MoviesTV, 8LL * 1024LL * 1024LL * 1024LL, 500,
                       1720000000LL, 7.2, QStringLiteral("v1.2"), 2300, 4500),
            makeResult(QStringLiteral("C"), QStringLiteral("Bravo Unrated Anime 2160p REMUX"), QStringLiteral("nyaa"),
                       QStringLiteral("Nyaa"), Category::Anime, 20LL * 1024LL * 1024LL * 1024LL, 900, 1700000000LL,
                       -1.0, // unrated sentinel
                       QStringLiteral("v2.0"), 4480, 2900),
            makeResult(QStringLiteral("D"), QStringLiteral("Delta Book EPUB"), QStringLiteral("libgen"),
                       QStringLiteral("LibGen"), Category::Books, 5LL * 1024LL * 1024LL, 10, 1715000000LL, 9.1,
                       QStringLiteral(""), 0, 0),
        });
        proxy.setSourceModel(&model);
    }

    TorrentTableModel model;
    TorrentProxyModel proxy;
};

} // namespace

TEST_F(TorrentProxyModelTest, SortsSingleFieldAscendingAndDescendingForAllColumns) {
    proxy.setPrimarySort(TorrentProxyModel::SortField::Version, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Version, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::UploadTime, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::UploadTime, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D"), QStringLiteral("B")}));

    // 5. Rating (CRITICAL: unrated C (-1.0) MUST sort last in BOTH asc and desc!)
    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D"), QStringLiteral("C")}));

    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));
}

TEST_F(TorrentProxyModelTest, CompositePrimaryAndSecondarySorting) {
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setSecondarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    model.appendResults({makeResult(QStringLiteral("E"), QStringLiteral("Echo Smaller 8.8"), QStringLiteral("yts"),
                                    QStringLiteral("YTS"), Category::MoviesTV, 2LL * 1024LL * 1024LL * 1024LL, 50,
                                    1712000000LL, 8.8, QStringLiteral("v1.0"), 2000, 2000)});

    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);
    proxy.setSecondarySort(TorrentProxyModel::SortField::Size, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("E"), QStringLiteral("A"),
                                              QStringLiteral("B"), QStringLiteral("C")}));
}

TEST_F(TorrentProxyModelTest, AdvancedFiltersAndReset) {
    TorrentProxyModel::FilterCriteria f;

    f.minSeeders = 200;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 2); // B(500), C(900)

    f = {};
    f.minSizeBytes = 10LL * 1024LL * 1024LL * 1024LL;
    f.maxSizeBytes = 30LL * 1024LL * 1024LL * 1024LL;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    f = {};
    f.minVideoQualityScore = 4000;
    f.minAudioQualityScore = 5000;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A")}));

    f = {};
    f.allowedProviders = {QStringLiteral("yts"), QStringLiteral("libgen")};
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 2);

    f = {};
    f.category = Category::Anime;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    f = {};
    f.ratedOnly = true;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 3); // A, B, D (excludes unrated C)

    f = {};
    f.keyword = QStringLiteral("remux anime");
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    proxy.resetFilters();
    EXPECT_EQ(proxy.rowCount(), 4);
}

TEST(SearchOrchestratorRelevanceTest, FiltersUnrelatedResultsForBangumiAndImdbQueries) {
    SearchQuery bgmQuery;
    bgmQuery.rawQuery = QStringLiteral("bgm:554779");
    bgmQuery.effectiveQuery = QStringLiteral("学生会也有洞！");
    MetadataInfo bgmMeta;
    bgmMeta.idType = MetadataIdType::Bangumi;
    bgmMeta.idValue = QStringLiteral("554779");
    bgmMeta.bangumiId = QStringLiteral("554779");
    bgmMeta.title = QStringLiteral("学生会也有洞！");
    bgmMeta.originalTitle = QStringLiteral("生徒会にも穴はある！");
    bgmMeta.rating = 7.8;
    bgmMeta.searchAliases = {
        QStringLiteral("学生会也有洞！"),
        QStringLiteral("生徒会にも穴はある！"),
        QStringLiteral("Seitokai ni mo Ana wa Aru!"),
    };
    bgmQuery.metadata = bgmMeta;

    TorrentResult cnMatch;
    cnMatch.title = QStringLiteral("[TV版&无修版] 学生会也有洞！ - EP05 [1080p]");
    double score = 0.0;
    EXPECT_TRUE(SearchOrchestrator::isResultRelevant(cnMatch, bgmQuery, &score));
    EXPECT_GE(score, 90.0);

    TorrentResult jpMatch;
    jpMatch.title = QStringLiteral("[LoliHouse] 生徒会にも穴はある！ - 01 [WebRip 1080p HEVC-10bit]");
    score = 0.0;
    EXPECT_TRUE(SearchOrchestrator::isResultRelevant(jpMatch, bgmQuery, &score));
    EXPECT_GE(score, 90.0);

    TorrentResult latinMatch;
    latinMatch.title = QStringLiteral("[SubsPlease] Seitokai ni mo Ana wa Aru! - 02 (1080p)");
    score = 0.0;
    EXPECT_TRUE(SearchOrchestrator::isResultRelevant(latinMatch, bgmQuery, &score));
    EXPECT_GE(score, 85.0);

    TorrentResult dunePollution;
    dunePollution.title = QStringLiteral("Dune Part Two (2024) 2160p UHD BluRay");
    dunePollution.imdbId = QStringLiteral("tt15239678");
    EXPECT_FALSE(SearchOrchestrator::isResultRelevant(dunePollution, bgmQuery));

    TorrentResult catPollution;
    catPollution.title = QStringLiteral("The Cat in the Hat (2026) 1080p WEB-DL");
    EXPECT_FALSE(SearchOrchestrator::isResultRelevant(catPollution, bgmQuery));

    SearchQuery imdbQuery;
    imdbQuery.rawQuery = QStringLiteral("tt0111161");
    imdbQuery.effectiveQuery = QStringLiteral("The Shawshank Redemption");
    MetadataInfo imdbMeta;
    imdbMeta.idType = MetadataIdType::Imdb;
    imdbMeta.idValue = QStringLiteral("tt0111161");
    imdbMeta.imdbId = QStringLiteral("tt0111161");
    imdbMeta.title = QStringLiteral("The Shawshank Redemption");
    imdbQuery.metadata = imdbMeta;

    TorrentResult imdbExact;
    imdbExact.title = QStringLiteral("Shawshank.1994.2160p.REMUX");
    imdbExact.imdbId = QStringLiteral("tt0111161");
    score = 0.0;
    EXPECT_TRUE(SearchOrchestrator::isResultRelevant(imdbExact, imdbQuery, &score));
    EXPECT_DOUBLE_EQ(score, 100.0);

    TorrentResult imdbMismatch;
    imdbMismatch.title = QStringLiteral("The Shawshank Redemption (1994) 1080p");
    imdbMismatch.imdbId = QStringLiteral("tt9999999");
    EXPECT_FALSE(SearchOrchestrator::isResultRelevant(imdbMismatch, imdbQuery));

    TorrentResult imdbNoFieldTitleMatch;
    imdbNoFieldTitleMatch.title = QStringLiteral("The.Shawshank.Redemption.1994.1080p.BluRay.x265");
    score = 0.0;
    EXPECT_TRUE(SearchOrchestrator::isResultRelevant(imdbNoFieldTitleMatch, imdbQuery, &score));
    EXPECT_GE(score, 85.0);
}

TEST(SubtitleGroupTreeModelTest, GroupsDeduplicatesSortsEpisodesAndFollowsProxyFilter) {
    auto makeFansub = [](const QString& id, const QString& title, const QString& providerId,
                         const QString& providerName, int seeders, const QString& hash) {
        TorrentResult r;
        r.id = id;
        r.title = title;
        r.providerId = providerId;
        r.providerName = providerName;
        r.category = Category::Anime;
        r.sizeBytes = 600LL * 1024LL * 1024LL;
        r.seeders = seeders;
        r.leechers = 5;
        r.infoHash = hash;
        r.magnetUri = hash.isEmpty() ? QString() : buildMagnetUri(hash, title);
        r.uploadTime = QDateTime::fromSecsSinceEpoch(1720000000LL, QTimeZone(0));
        ReleaseMetadataParser::enrich(r);
        return r;
    };

    TorrentTableModel tableModel;
    TorrentProxyModel proxyModel;
    proxyModel.setSourceModel(&tableModel);

    SubtitleGroupTreeModel treeModel;
    treeModel.setSourceProxyModel(&proxyModel);

    tableModel.appendResults({
        makeFansub(QStringLiteral("l10"), QStringLiteral("[LoliHouse] Frieren - 10 [1080p HEVC]"),
                   QStringLiteral("dmhy"), QStringLiteral("DMHY"), 80,
                   QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")),
        makeFansub(QStringLiteral("l02"), QStringLiteral("[lolihouse] Frieren - 02 [1080p HEVC]"),
                   QStringLiteral("mikan"), QStringLiteral("Mikan"), 45,
                   QStringLiteral("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")),
        makeFansub(QStringLiteral("l02_dup"), QStringLiteral("[LoliHouse] Frieren - 02 [1080p HEVC]"),
                   QStringLiteral("knaben"), QStringLiteral("Knaben"), 120,
                   QStringLiteral("BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB")),
        makeFansub(QStringLiteral("l01"), QStringLiteral("[LoliHouse] Frieren - 01 [1080p HEVC]"),
                   QStringLiteral("dmhy"), QStringLiteral("DMHY"), 90,
                   QStringLiteral("cccccccccccccccccccccccccccccccccccccccc")),
        makeFansub(QStringLiteral("l055"), QStringLiteral("[LoliHouse] Frieren - 05.5 [1080p HEVC]"),
                   QStringLiteral("dmhy"), QStringLiteral("DMHY"), 70,
                   QStringLiteral("dddddddddddddddddddddddddddddddddddddddd")),
        makeFansub(QStringLiteral("lbatch"), QStringLiteral("[LoliHouse] Frieren - 01-12 合集 [1080p HEVC]"),
                   QStringLiteral("nyaa"), QStringLiteral("Nyaa"), 200,
                   QStringLiteral("eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee")),
        makeFansub(QStringLiteral("m01"), QStringLiteral("【喵萌奶茶屋】★10月新番★[Frieren][01][1080p]"),
                   QStringLiteral("mikan"), QStringLiteral("Mikan"), 60,
                   QStringLiteral("1111111111111111111111111111111111111111")),
        // Uncategorized item (non-group leading tag skipped -> empty releaseGroup -> must sort LAST!)
        makeFansub(QStringLiteral("u01"), QStringLiteral("[TV版&无修版] Frieren - EP03 [1080p]"),
                   QStringLiteral("dmhy"), QStringLiteral("DMHY"), 500, QString()),
    });

    treeModel.rebuildNow();

    ASSERT_EQ(treeModel.groupCount(), 3);
    const QModelIndex g0 = treeModel.index(0, 0);
    const QModelIndex g1 = treeModel.index(1, 0);
    const QModelIndex g2 = treeModel.index(2, 0);

    EXPECT_TRUE(treeModel.isGroupIndex(g0));
    EXPECT_EQ(treeModel.groupName(g0), QStringLiteral("LoliHouse"));
    EXPECT_EQ(treeModel.groupName(g1), QStringLiteral("喵萌奶茶屋"));
    EXPECT_EQ(treeModel.groupName(g2), QStringLiteral("Uncategorized"));

    ASSERT_EQ(treeModel.rowCount(g0), 5);
    QStringList ascEpisodes;
    for (int r = 0; r < treeModel.rowCount(g0); ++r) {
        const auto res = treeModel.resultForIndex(treeModel.index(r, 0, g0));
        ASSERT_TRUE(res.has_value());
        ascEpisodes.append(res->episodeLabel);
    }
    EXPECT_EQ(ascEpisodes, (QStringList{QStringLiteral("EP01"), QStringLiteral("EP02"), QStringLiteral("EP05.5"),
                                        QStringLiteral("EP10"), QStringLiteral("EP01-12")}));

    const QModelIndex ep02Idx = treeModel.index(1, SubtitleGroupTreeModel::ColSite, g0);
    const auto ep02 = treeModel.resultForIndex(ep02Idx);
    ASSERT_TRUE(ep02.has_value());
    EXPECT_EQ(ep02->seeders, 120);
    EXPECT_EQ(ep02->providerId, QStringLiteral("knaben"));
    EXPECT_EQ(treeModel.data(ep02Idx, Qt::DisplayRole).toString(), QStringLiteral("Knaben (+1)"));

    treeModel.setEpisodeSortOrder(Qt::DescendingOrder);
    QStringList descEpisodes;
    for (int r = 0; r < treeModel.rowCount(g0); ++r) {
        const auto res = treeModel.resultForIndex(treeModel.index(r, 0, g0));
        ASSERT_TRUE(res.has_value());
        descEpisodes.append(res->episodeLabel);
    }
    EXPECT_EQ(descEpisodes, (QStringList{QStringLiteral("EP10"), QStringLiteral("EP05.5"), QStringLiteral("EP02"),
                                         QStringLiteral("EP01"), QStringLiteral("EP01-12")}));

    treeModel.setDeduplicateByHash(false);
    EXPECT_EQ(treeModel.rowCount(g0), 6);
    treeModel.setDeduplicateByHash(true);
    EXPECT_EQ(treeModel.rowCount(g0), 5);

    TorrentProxyModel::FilterCriteria filter;
    filter.keyword = QStringLiteral("喵萌");
    proxyModel.setFilterCriteria(filter);
    treeModel.rebuildNow();
    ASSERT_EQ(treeModel.groupCount(), 1);
    EXPECT_EQ(treeModel.groupName(treeModel.index(0, 0)), QStringLiteral("喵萌奶茶屋"));

    proxyModel.resetFilters();
    tableModel.appendResults({
        makeFansub(QStringLiteral("t01"), QStringLiteral("[ToonsHub] Frieren - 01 [1080p HEVC]"),
                   QStringLiteral("nyaa"), QStringLiteral("Nyaa"), 1599,
                   QStringLiteral("2222222222222222222222222222222222222222")),
    });
    proxyModel.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    treeModel.rebuildNow();
    ASSERT_EQ(treeModel.groupCount(), 4);
    EXPECT_EQ(treeModel.groupName(treeModel.index(0, 0)), QStringLiteral("ToonsHub"));
    EXPECT_EQ(treeModel.groupName(treeModel.index(1, 0)), QStringLiteral("LoliHouse"));
    EXPECT_EQ(treeModel.groupName(treeModel.index(2, 0)), QStringLiteral("喵萌奶茶屋"));
    EXPECT_EQ(treeModel.groupName(treeModel.index(3, 0)), QStringLiteral("Uncategorized"));

    proxyModel.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::DescendingOrder);
    treeModel.rebuildNow();
    EXPECT_EQ(treeModel.groupName(treeModel.index(0, 0)), QStringLiteral("LoliHouse"));
    EXPECT_EQ(treeModel.groupName(treeModel.index(3, 0)), QStringLiteral("Uncategorized"));
}

TEST(DeduplicationTest, NormalizesBase32AndHexHashesAndDeduplicatesAcrossTableAndTreeViews) {
    const QString base32Hash = QStringLiteral("MFRGGZDFMZTWQ2LKNNWG23TPOBYXE43U");
    const QString hexHash = QStringLiteral("6162636465666768696a6b6c6d6e6f7071727374");
    EXPECT_EQ(normalizeInfoHash(base32Hash), hexHash);
    EXPECT_EQ(normalizeInfoHash(QStringLiteral("urn:btih:") + hexHash.toUpper()), hexHash);

    TorrentResult dmhyChs;
    dmhyChs.id = QStringLiteral("dmhy:ep09chs");
    dmhyChs.providerId = QStringLiteral("dmhy");
    dmhyChs.providerName = QStringLiteral("DMHY (动漫花园)");
    dmhyChs.title = QStringLiteral("【喵萌奶茶屋】★10月新番★[学生会也有洞][09][1080p][简日双语]");
    dmhyChs.infoHash = base32Hash;
    dmhyChs.magnetUri = QStringLiteral("magnet:?xt=urn:btih:") + base32Hash;
    dmhyChs.sizeBytes = -1;
    dmhyChs.seeders = -1;
    dmhyChs.category = Category::Anime;
    ReleaseMetadataParser::enrich(dmhyChs);

    TorrentResult knabenChs;
    knabenChs.id = QStringLiteral("knaben:ep09chs");
    knabenChs.providerId = QStringLiteral("knaben");
    knabenChs.providerName = QStringLiteral("Knaben (Nyaa)");
    knabenChs.title = dmhyChs.title;
    knabenChs.infoHash = hexHash;
    knabenChs.magnetUri = buildMagnetUri(hexHash, knabenChs.title);
    knabenChs.sizeBytes = 424LL * 1024LL * 1024LL;
    knabenChs.seeders = 179;
    knabenChs.leechers = 1;
    knabenChs.category = Category::Anime;
    ReleaseMetadataParser::enrich(knabenChs);

    // Traditional Chinese variant with a distinct hash must NOT be merged with Simplified Chinese.
    TorrentResult dmhyCht;
    dmhyCht.id = QStringLiteral("dmhy:ep09cht");
    dmhyCht.providerId = QStringLiteral("dmhy");
    dmhyCht.providerName = QStringLiteral("DMHY (动漫花园)");
    dmhyCht.title = QStringLiteral("【喵萌奶茶屋】★10月新番★[學生會也有洞][09][1080p][繁日雙語]");
    dmhyCht.infoHash = QStringLiteral("9999999999999999999999999999999999999999");
    dmhyCht.category = Category::Anime;
    ReleaseMetadataParser::enrich(dmhyCht);

    TorrentTableModel tableModel;
    tableModel.setDeduplicateResults(true);
    tableModel.appendResults({dmhyChs, dmhyCht});
    EXPECT_EQ(tableModel.rowCount(), 2);

    tableModel.appendResults({knabenChs});
    ASSERT_EQ(tableModel.rowCount(), 2);

    const auto merged = tableModel.resultAt(0);
    ASSERT_TRUE(merged.has_value());
    EXPECT_EQ(merged->providerId, QStringLiteral("knaben"));
    EXPECT_EQ(merged->seeders, 179);
    EXPECT_EQ(merged->sizeBytes, 424LL * 1024LL * 1024LL);
    EXPECT_EQ(merged->infoHash, hexHash);
    EXPECT_EQ(merged->mergedProviders.size(), 2);
    EXPECT_EQ(tableModel.data(tableModel.index(0, TorrentTableModel::ColSite), Qt::DisplayRole).toString(),
              QStringLiteral("Knaben (Nyaa) (+1)"));

    TorrentProxyModel proxy;
    proxy.setSourceModel(&tableModel);
    TorrentProxyModel::FilterCriteria siteFilter;
    siteFilter.allowedProviders = {QStringLiteral("dmhy")};
    proxy.setFilterCriteria(siteFilter);
    EXPECT_EQ(proxy.rowCount(), 2);

    TorrentTableModel rawTable;
    rawTable.appendResults({dmhyChs, knabenChs, dmhyCht});
    TorrentProxyModel rawProxy;
    rawProxy.setSourceModel(&rawTable);
    SubtitleGroupTreeModel tree;
    tree.setSourceProxyModel(&rawProxy);
    tree.rebuildNow();
    ASSERT_EQ(tree.groupCount(), 2);
    EXPECT_EQ(tree.groupName(tree.index(0, 0)), QStringLiteral("喵萌奶茶屋 \u00B7 Simplified"));
    EXPECT_EQ(tree.rowCount(tree.index(0, 0)), 1);
    EXPECT_EQ(tree.groupName(tree.index(1, 0)), QStringLiteral("喵萌奶茶屋 \u00B7 Traditional"));
    EXPECT_EQ(tree.rowCount(tree.index(1, 0)), 1);

    TorrentResult mirrorRepack = knabenChs;
    mirrorRepack.id = QStringLiteral("acgnx:ep09chs");
    mirrorRepack.providerId = QStringLiteral("acgnx");
    mirrorRepack.providerName = QStringLiteral("AcgnX");
    mirrorRepack.title = QStringLiteral("[喵萌奶茶屋]★10月新番★[学生会也有洞][09][1080p][简日双语]");
    mirrorRepack.infoHash = QStringLiteral("7777777777777777777777777777777777777777");
    mirrorRepack.seeders = 12;
    tableModel.appendResults({mirrorRepack});
    EXPECT_EQ(tableModel.rowCount(), 2);
    EXPECT_EQ(tableModel.resultAt(0)->mergedProviders.size(), 3);
}

TEST(TorrentSortComparatorAndA11yTest, SharedComparatorAndAccessibleTextRolesWork) {
    const TorrentResult a = makeResult(
        QStringLiteral("a"), QStringLiteral("Alpha Direct Release"), QStringLiteral("hshop"), QStringLiteral("hShop"),
        Category::Games, 1024LL * 1024LL * 500LL, 25, 1720000000LL, 8.5, QStringLiteral("v1.0"), 2000, 3200);
    TorrentResult directA = a;
    directA.isDirectDownload = true;
    directA.releaseGroup = QStringLiteral("GroupA");
    directA.leechers = 4;

    TorrentResult unratedB = makeResult(QStringLiteral("b"), QStringLiteral("Beta Unrated"), QStringLiteral("dmhy"),
                                        QStringLiteral("DMHY"), Category::Anime, -1, -1, 0, -1.0, QString(), 0, 0);
    unratedB.leechers = -1;

    EXPECT_LT(compareTorrentResultField(TorrentSortField::Rating, Qt::DescendingOrder, directA, unratedB), 0);
    EXPECT_LT(compareTorrentResultField(TorrentSortField::Rating, Qt::AscendingOrder, directA, unratedB), 0);
    EXPECT_TRUE(shouldTorrentAppearBefore(directA, unratedB, TorrentSortField::Seeders, Qt::DescendingOrder,
                                          TorrentSortField::Title, Qt::AscendingOrder));

    TorrentTableModel table;
    table.appendResults({directA, unratedB});
    table.setFavorite(directA.id, true);

    EXPECT_TRUE(table.data(table.index(0, TorrentTableModel::ColTitle), Qt::DisplayRole)
                    .toString()
                    .contains(QStringLiteral("[Direct]")));
    const QString titleA11y =
        table.data(table.index(0, TorrentTableModel::ColTitle), Qt::AccessibleTextRole).toString();
    EXPECT_TRUE(titleA11y.contains(QStringLiteral("Alpha Direct Release")));
    EXPECT_FALSE(titleA11y.contains(QChar(0x2605)));

    const QString ratingA11y =
        table.data(table.index(0, TorrentTableModel::ColRating), Qt::AccessibleTextRole).toString();
    EXPECT_TRUE(ratingA11y.contains(QStringLiteral("8.5")));
    EXPECT_FALSE(ratingA11y.contains(QChar(0x2605)));

    const QString seedersA11y =
        table.data(table.index(0, TorrentTableModel::ColSeeders), Qt::AccessibleTextRole).toString();
    EXPECT_TRUE(seedersA11y.contains(QStringLiteral("25")));
    EXPECT_FALSE(seedersA11y.contains(QLatin1Char('/')));

    const QString missingRatingA11y =
        table.data(table.index(1, TorrentTableModel::ColRating), Qt::AccessibleTextRole).toString();
    EXPECT_FALSE(missingRatingA11y.isEmpty());
    EXPECT_FALSE(missingRatingA11y.contains(QChar(0x2014)));

    TorrentProxyModel proxy;
    proxy.setSourceModel(&table);
    SubtitleGroupTreeModel tree;
    tree.setSourceProxyModel(&proxy);
    tree.rebuildNow();
    ASSERT_GE(tree.groupCount(), 1);
    const QModelIndex g0 = tree.index(0, 0);
    const QModelIndex c0 = tree.index(0, 0, g0);
    ASSERT_TRUE(c0.isValid());
    EXPECT_TRUE(tree.data(c0, Qt::DisplayRole).toString().contains(QStringLiteral("[Direct]")));
    EXPECT_FALSE(tree.data(g0, Qt::AccessibleTextRole).toString().isEmpty());
    EXPECT_FALSE(tree.data(c0, Qt::AccessibleTextRole).toString().isEmpty());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

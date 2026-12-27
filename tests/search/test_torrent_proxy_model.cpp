// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/search/SearchOrchestrator.h"
#include "features/search/TorrentProxyModel.h"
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
        r.uploadTime = QDateTime::fromSecsSinceEpoch(epochSecs, QTimeZone::utc());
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
    // 1. Version (natural sort: v1.2 < v1.10 < v2.0; missing D always last)
    proxy.setPrimarySort(TorrentProxyModel::SortField::Version, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Version, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    // 2. Size
    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    // 3. Seeders
    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    // 4. UploadTime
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

    // 6. VideoQuality (unscored D=0 sorts last in both asc & desc)
    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    // 7. AudioQuality (unscored D=0 sorts last in both asc & desc)
    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    // 8. Title
    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B")}));

    // 9. Site
    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("D"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));
}

TEST_F(TorrentProxyModelTest, CompositePrimaryAndSecondarySorting) {
    // A and C both have VideoQuality=4480.
    // VideoQuality DESC + Seeders DESC => C (900) before A (150)
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    // VideoQuality DESC + AudioQuality DESC => A (5200) before C (2900)
    proxy.setSecondarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy),
              (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    // Add a tied Rating item to verify Rating DESC + Size ASC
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

    // minSeeders
    f.minSeeders = 200;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 2); // B(500), C(900)

    // min/max sizeBytes
    f = {};
    f.minSizeBytes = 10LL * 1024LL * 1024LL * 1024LL;
    f.maxSizeBytes = 30LL * 1024LL * 1024LL * 1024LL;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    // minVideoQualityScore + minAudioQualityScore
    f = {};
    f.minVideoQualityScore = 4000;
    f.minAudioQualityScore = 5000;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A")}));

    // allowedProviders
    f = {};
    f.allowedProviders = {QStringLiteral("yts"), QStringLiteral("libgen")};
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 2);

    // category
    f = {};
    f.category = Category::Anime;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    // ratedOnly
    f = {};
    f.ratedOnly = true;
    proxy.setFilterCriteria(f);
    EXPECT_EQ(proxy.rowCount(), 3); // A, B, D (excludes unrated C)

    // keyword
    f = {};
    f.keyword = QStringLiteral("remux anime");
    proxy.setFilterCriteria(f);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C")}));

    // resetFilters
    proxy.resetFilters();
    EXPECT_EQ(proxy.rowCount(), 4);
}

TEST(SearchOrchestratorRelevanceTest, FiltersUnrelatedResultsForBangumiAndImdbQueries) {
    // 1. Bangumi ID query (bgm:554779 -> 学生会也有洞！ / 生徒会にも穴はある！)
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

    // 2. IMDb ID query (direct match accepted, mismatched IMDb rejected even if title matches)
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

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

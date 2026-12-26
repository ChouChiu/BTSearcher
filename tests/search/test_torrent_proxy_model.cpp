// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/search/TorrentProxyModel.h"
#include "features/search/TorrentTableModel.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>

#include <gtest/gtest.h>

using namespace btsearcher;

namespace {

TorrentResult makeResult(
    const QString& id,
    const QString& title,
    const QString& providerId,
    const QString& providerName,
    Category category,
    qint64 sizeBytes,
    int seeders,
    qint64 epochSecs,
    double rating,
    const QString& version,
    int videoScore,
    int audioScore
) {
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
            makeResult(
                QStringLiteral("A"),
                QStringLiteral("Charlie Film 2160p REMUX"),
                QStringLiteral("yts"),
                QStringLiteral("YTS"),
                Category::MoviesTV,
                40LL * 1024LL * 1024LL * 1024LL,
                150,
                1710000000LL,
                8.8,
                QStringLiteral("v1.10"),
                4480,
                5200
            ),
            makeResult(
                QStringLiteral("B"),
                QStringLiteral("Alpha Film 1080p BluRay"),
                QStringLiteral("piratebay"),
                QStringLiteral("The Pirate Bay"),
                Category::MoviesTV,
                8LL * 1024LL * 1024LL * 1024LL,
                500,
                1720000000LL,
                7.2,
                QStringLiteral("v1.2"),
                2300,
                4500
            ),
            makeResult(
                QStringLiteral("C"),
                QStringLiteral("Bravo Unrated Anime 2160p REMUX"),
                QStringLiteral("nyaa"),
                QStringLiteral("Nyaa"),
                Category::Anime,
                20LL * 1024LL * 1024LL * 1024LL,
                900,
                1700000000LL,
                -1.0, // unrated sentinel
                QStringLiteral("v2.0"),
                4480,
                2900
            ),
            makeResult(
                QStringLiteral("D"),
                QStringLiteral("Delta Book EPUB"),
                QStringLiteral("libgen"),
                QStringLiteral("LibGen"),
                Category::Books,
                5LL * 1024LL * 1024LL,
                10,
                1715000000LL,
                9.1,
                QStringLiteral(""),
                0,
                0
            ),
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
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Version, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    // 2. Size
    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Size, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    // 3. Seeders
    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Seeders, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    // 4. UploadTime
    proxy.setPrimarySort(TorrentProxyModel::SortField::UploadTime, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("B"), QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::UploadTime, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D"), QStringLiteral("B")}));

    // 5. Rating (CRITICAL: unrated C (-1.0) MUST sort last in BOTH asc and desc!)
    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D"), QStringLiteral("C")}));

    // 6. VideoQuality (unscored D=0 sorts last in both asc & desc)
    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    // 7. AudioQuality (unscored D=0 sorts last in both asc & desc)
    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::AudioQuality, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("D")}));

    // 8. Title
    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("D")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Title, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B")}));

    // 9. Site
    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::AscendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("D"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("A")}));

    proxy.setPrimarySort(TorrentProxyModel::SortField::Site, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}));
}

TEST_F(TorrentProxyModelTest, CompositePrimaryAndSecondarySorting) {
    // A and C both have VideoQuality=4480.
    // VideoQuality DESC + Seeders DESC => C (900) before A (150)
    proxy.setPrimarySort(TorrentProxyModel::SortField::VideoQuality, Qt::DescendingOrder);
    proxy.setSecondarySort(TorrentProxyModel::SortField::Seeders, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("C"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("D")}));

    // VideoQuality DESC + AudioQuality DESC => A (5200) before C (2900)
    proxy.setSecondarySort(TorrentProxyModel::SortField::AudioQuality, Qt::DescendingOrder);
    EXPECT_EQ(orderedIds(proxy), (QStringList{QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("B"), QStringLiteral("D")}));

    // Add a tied Rating item to verify Rating DESC + Size ASC
    model.appendResults({
        makeResult(
            QStringLiteral("E"),
            QStringLiteral("Echo Smaller 8.8"),
            QStringLiteral("yts"),
            QStringLiteral("YTS"),
            Category::MoviesTV,
            2LL * 1024LL * 1024LL * 1024LL,
            50,
            1712000000LL,
            8.8,
            QStringLiteral("v1.0"),
            2000,
            2000
        )
    });

    proxy.setPrimarySort(TorrentProxyModel::SortField::Rating, Qt::DescendingOrder);
    proxy.setSecondarySort(TorrentProxyModel::SortField::Size, Qt::AscendingOrder);
    EXPECT_EQ(
        orderedIds(proxy),
        (QStringList{QStringLiteral("D"), QStringLiteral("E"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")})
    );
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

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

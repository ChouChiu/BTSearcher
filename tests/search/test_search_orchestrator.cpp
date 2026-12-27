// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataResolver.h"
#include "features/providers/ISiteProvider.h"
#include "features/search/SearchOrchestrator.h"
#include "shared/net/HttpClient.h"
#include "shared/storage/AppDatabase.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <gtest/gtest.h>

#include <memory>
#include <utility>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

namespace {

void pumpEvents(int ms = 50) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

class MockSiteProvider final : public ISiteProvider {
public:
    MockSiteProvider(QString id, QString name, QList<Category> cats, QString mockUrl)
        : m_id(std::move(id)), m_name(std::move(name)), m_cats(std::move(cats)), m_mockUrl(std::move(mockUrl)) {}

    [[nodiscard]] QString id() const override { return m_id; }
    [[nodiscard]] QString displayName() const override { return m_name; }
    [[nodiscard]] QString defaultBaseUrl() const override { return m_mockUrl; }
    [[nodiscard]] QList<Category> supportedCategories() const override { return m_cats; }

    void search(const SearchQuery& query, const SiteConfig&, HttpClient& http, QObject* context,
                SearchCallback callback) override {
        ++searchCallCount;
        lastQuery = query;
        if (m_delayMs > 0) {
            QPointer<QObject> guard(context);
            QTimer::singleShot(m_delayMs, context, [this, guard, cb = std::move(callback)]() mutable {
                if (!guard || !cb) {
                    return;
                }
                if (!m_error.isEmpty()) {
                    cb(std::unexpected(m_error));
                } else {
                    cb(m_results);
                }
            });
            return;
        }

        RequestOptions opts;
        http.get(QUrl(m_mockUrl + QStringLiteral("/search")), opts, context,
                 [this, cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                     if (!cb) {
                         return;
                     }
                     if (!resp.has_value()) {
                         cb(std::unexpected(resp.error()));
                         return;
                     }
                     if (!resp->isSuccess()) {
                         cb(std::unexpected(QStringLiteral("HTTP %1").arg(resp->statusCode)));
                         return;
                     }
                     if (!m_error.isEmpty()) {
                         cb(std::unexpected(m_error));
                         return;
                     }
                     cb(m_results);
                 });
    }

    int searchCallCount = 0;
    SearchQuery lastQuery;
    QList<TorrentResult> m_results;
    QString m_error;
    int m_delayMs = 0;

private:
    QString m_id;
    QString m_name;
    QList<Category> m_cats;
    QString m_mockUrl;
};

TorrentResult makeItem(const QString& providerId, const QString& title, const QString& hash, Category cat) {
    TorrentResult item;
    item.providerId = providerId;
    item.title = title;
    item.infoHash = hash;
    item.category = cat;
    item.seeders = 42;
    return item;
}

} // namespace

TEST(SearchOrchestratorTest, CategoryDispatchFiltersSpecialistsAndKeepsGeneralAggregators) {
    HttpClient http;
    http.setMockTransport([](const QUrl&, const RequestOptions&) -> std::optional<HttpResponse> {
        HttpResponse r;
        r.statusCode = 200;
        r.body = "ok";
        return r;
    });

    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());
    MetadataResolver resolver(http, db);
    SearchOrchestrator orchestrator(http, resolver);

    auto booksSpecialist =
        std::make_shared<MockSiteProvider>(QStringLiteral("books_spec"), QStringLiteral("BooksSpec"),
                                           QList<Category>{Category::Books}, QStringLiteral("https://books.mock"));
    auto gamesSpecialist =
        std::make_shared<MockSiteProvider>(QStringLiteral("games_spec"), QStringLiteral("GamesSpec"),
                                           QList<Category>{Category::Games}, QStringLiteral("https://games.mock"));
    auto generalAgg = std::make_shared<MockSiteProvider>(
        QStringLiteral("general_agg"), QStringLiteral("GeneralAgg"),
        QList<Category>{Category::All, Category::Books, Category::Games, Category::MoviesTV},
        QStringLiteral("https://agg.mock"));
    auto disabledBooks =
        std::make_shared<MockSiteProvider>(QStringLiteral("disabled_books"), QStringLiteral("DisabledBooks"),
                                           QList<Category>{Category::Books}, QStringLiteral("https://disabled.mock"));

    booksSpecialist->m_results = {makeItem(QStringLiteral("books_spec"), QStringLiteral("Dune Frank Herbert EPUB"),
                                           QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"),
                                           Category::Books)};
    gamesSpecialist->m_results = {makeItem(QStringLiteral("games_spec"), QStringLiteral("Dune Awakening PC"),
                                           QStringLiteral("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"),
                                           Category::Games)};
    generalAgg->m_results = {makeItem(QStringLiteral("general_agg"), QStringLiteral("Dune Complete Collection"),
                                      QStringLiteral("cccccccccccccccccccccccccccccccccccccccc"), Category::Books)};

    orchestrator.setProviders({booksSpecialist, gamesSpecialist, generalAgg, disabledBooks});

    AppSettings settings;
    SiteConfig disabledCfg;
    disabledCfg.id = QStringLiteral("disabled_books");
    disabledCfg.enabled = false;
    settings.sites.append(disabledCfg);

    int finishedTotal = -1;
    QObject::connect(&orchestrator, &SearchOrchestrator::searchFinished, [&](int total) { finishedTotal = total; });

    // Books search must dispatch ONLY booksSpecialist + generalAgg (NOT gamesSpecialist or disabledBooks!)
    orchestrator.startSearch(QStringLiteral("Dune"), Category::Books, {}, settings);
    pumpEvents();

    EXPECT_EQ(booksSpecialist->searchCallCount, 1);
    EXPECT_EQ(generalAgg->searchCallCount, 1);
    EXPECT_EQ(gamesSpecialist->searchCallCount, 0);
    EXPECT_EQ(disabledBooks->searchCallCount, 0);
    EXPECT_EQ(finishedTotal, 2);

    // Category::All dispatches all enabled providers (including gamesSpecialist)
    finishedTotal = -1;
    orchestrator.startSearch(QStringLiteral("Dune"), Category::All, {}, settings);
    pumpEvents();

    EXPECT_EQ(booksSpecialist->searchCallCount, 2);
    EXPECT_EQ(generalAgg->searchCallCount, 2);
    EXPECT_EQ(gamesSpecialist->searchCallCount, 1);
    EXPECT_EQ(disabledBooks->searchCallCount, 0);
    EXPECT_EQ(finishedTotal, 3);
}

TEST(SearchOrchestratorTest, ConcurrentFanOutAggregatesResultsAndReportsProviderErrors) {
    HttpClient http;
    http.setMockTransport([](const QUrl& url, const RequestOptions&) -> std::optional<HttpResponse> {
        HttpResponse r;
        if (url.host() == QLatin1String("fail.mock")) {
            r.statusCode = 503;
            r.errorString = QStringLiteral("Service Unavailable");
            return r;
        }
        r.statusCode = 200;
        r.body = "ok";
        return r;
    });

    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());
    MetadataResolver resolver(http, db);
    SearchOrchestrator orchestrator(http, resolver);

    auto p1 = std::make_shared<MockSiteProvider>(QStringLiteral("p1"), QStringLiteral("P1"),
                                                 QList<Category>{Category::All}, QStringLiteral("https://p1.mock"));
    auto p2 = std::make_shared<MockSiteProvider>(QStringLiteral("p2"), QStringLiteral("P2"),
                                                 QList<Category>{Category::All}, QStringLiteral("https://p2.mock"));
    auto pFail =
        std::make_shared<MockSiteProvider>(QStringLiteral("pfail"), QStringLiteral("PFail"),
                                           QList<Category>{Category::All}, QStringLiteral("https://fail.mock"));

    p1->m_results = {makeItem(QStringLiteral("p1"), QStringLiteral("Ubuntu 24.04 Desktop ISO"),
                              QStringLiteral("1111111111111111111111111111111111111111"), Category::Software)};
    p2->m_results = {makeItem(QStringLiteral("p2"), QStringLiteral("Ubuntu 24.04 Server ISO"),
                              QStringLiteral("2222222222222222222222222222222222222222"), Category::Software)};

    orchestrator.setProviders({p1, p2, pFail});

    QSet<QString> readyProviders;
    QSet<QString> errorProviders;
    int finishedTotal = -1;

    QObject::connect(&orchestrator, &SearchOrchestrator::providerResultsReady,
                     [&](const QString& id, const QList<TorrentResult>& items) {
                         if (!items.isEmpty()) {
                             readyProviders.insert(id);
                         }
                     });
    QObject::connect(&orchestrator, &SearchOrchestrator::providerStatusChanged,
                     [&](const QString& id, const QString&, bool isError) {
                         if (isError) {
                             errorProviders.insert(id);
                         }
                     });
    QObject::connect(&orchestrator, &SearchOrchestrator::searchFinished, [&](int total) { finishedTotal = total; });

    AppSettings settings;
    orchestrator.startSearch(QStringLiteral("Ubuntu"), Category::All, {}, settings);
    pumpEvents();

    EXPECT_FALSE(orchestrator.isSearching());
    EXPECT_EQ(readyProviders, (QSet<QString>{QStringLiteral("p1"), QStringLiteral("p2")}));
    EXPECT_EQ(errorProviders, (QSet<QString>{QStringLiteral("pfail")}));
    EXPECT_EQ(finishedTotal, 2);
}

TEST(SearchOrchestratorTest, CancellationAndGenerationGuardSuppressStaleResponses) {
    HttpClient http;
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());
    MetadataResolver resolver(http, db);
    SearchOrchestrator orchestrator(http, resolver);

    auto slowProvider =
        std::make_shared<MockSiteProvider>(QStringLiteral("slow"), QStringLiteral("Slow"),
                                           QList<Category>{Category::All}, QStringLiteral("https://slow.mock"));
    slowProvider->m_delayMs = 40;
    slowProvider->m_results = {makeItem(QStringLiteral("slow"), QStringLiteral("Stale Result"),
                                        QStringLiteral("9999999999999999999999999999999999999999"), Category::Other)};

    orchestrator.setProviders({slowProvider});

    int readyCount = 0;
    int finishedCount = 0;
    QObject::connect(&orchestrator, &SearchOrchestrator::providerResultsReady,
                     [&](const QString&, const QList<TorrentResult>&) { ++readyCount; });
    QObject::connect(&orchestrator, &SearchOrchestrator::searchFinished, [&](int) { ++finishedCount; });

    AppSettings settings;
    orchestrator.startSearch(QStringLiteral("Stale"), Category::All, {}, settings);
    EXPECT_TRUE(orchestrator.isSearching());
    orchestrator.cancelSearch();
    EXPECT_FALSE(orchestrator.isSearching());
    EXPECT_EQ(finishedCount, 1);

    pumpEvents(80);
    EXPECT_EQ(readyCount, 0);
    EXPECT_EQ(finishedCount, 1);
}

TEST(SearchOrchestratorTest, DownloadTorrentFileDetectsHtmlInterceptionAndAcceptsBencodedPayload) {
    HttpClient http;
    http.setMockTransport([](const QUrl& url, const RequestOptions&) -> std::optional<HttpResponse> {
        HttpResponse r;
        r.statusCode = 200;
        if (url.path() == QLatin1String("/valid.torrent")) {
            r.headers.insert("content-type", "application/x-bittorrent");
            r.body = QByteArray("d8:announce25:http://tracker.test/annce4:infod4:name4:teste");
            return r;
        }
        if (url.path() == QLatin1String("/login-page.torrent")) {
            r.headers.insert("content-type", "text/html; charset=utf-8");
            r.body = QByteArray("<!DOCTYPE html><html><body>Please log in</body></html>");
            return r;
        }
        if (url.path() == QLatin1String("/empty.torrent")) {
            r.body = QByteArray();
            return r;
        }
        return std::nullopt;
    });

    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());
    MetadataResolver resolver(http, db);
    SearchOrchestrator orchestrator(http, resolver);
    AppSettings settings;
    QObject ctx;

    // 1. Valid bencoded .torrent succeeds
    TorrentResult validItem;
    validItem.torrentDownloadUrl = QStringLiteral("https://tracker.mock/valid.torrent");
    std::expected<QByteArray, QString> validRes = std::unexpected(QStringLiteral("unset"));
    orchestrator.downloadTorrentFile(validItem, settings, &ctx,
                                     [&](std::expected<QByteArray, QString> r) { validRes = std::move(r); });
    pumpEvents();
    ASSERT_TRUE(validRes.has_value());
    EXPECT_TRUE(validRes->startsWith("d8:announce"));

    // 2. HTML interception fails cleanly without stale "authentication" wording
    TorrentResult htmlItem;
    htmlItem.torrentDownloadUrl = QStringLiteral("https://tracker.mock/login-page.torrent");
    std::expected<QByteArray, QString> htmlRes = QByteArray();
    orchestrator.downloadTorrentFile(htmlItem, settings, &ctx,
                                     [&](std::expected<QByteArray, QString> r) { htmlRes = std::move(r); });
    pumpEvents();
    ASSERT_FALSE(htmlRes.has_value());
    EXPECT_TRUE(htmlRes.error().contains(QStringLiteral("HTML"), Qt::CaseInsensitive));
    EXPECT_FALSE(htmlRes.error().contains(QStringLiteral("authentication"), Qt::CaseInsensitive));

    // 3. Empty body fails cleanly
    TorrentResult emptyItem;
    emptyItem.torrentDownloadUrl = QStringLiteral("https://tracker.mock/empty.torrent");
    std::expected<QByteArray, QString> emptyRes = QByteArray();
    orchestrator.downloadTorrentFile(emptyItem, settings, &ctx,
                                     [&](std::expected<QByteArray, QString> r) { emptyRes = std::move(r); });
    pumpEvents();
    ASSERT_FALSE(emptyRes.has_value());
}

TEST(SearchOrchestratorTest, MetadataIdResolutionHandsOffResolvedTitleAndImdbIdToProviders) {
    const QByteArray imdbFixture = loadFixtureBytes(QStringLiteral("imdb_suggestion.json"));
    HttpClient http;
    http.setMockTransport([&](const QUrl& url, const RequestOptions&) -> std::optional<HttpResponse> {
        HttpResponse r;
        r.statusCode = 200;
        if (url.host().contains(QLatin1String("media-imdb.com"))) {
            r.body = imdbFixture;
            return r;
        }
        r.body = "ok";
        return r;
    });

    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());
    MetadataResolver resolver(http, db);
    SearchOrchestrator orchestrator(http, resolver);

    auto movieProvider =
        std::make_shared<MockSiteProvider>(QStringLiteral("movie_mock"), QStringLiteral("MovieMock"),
                                           QList<Category>{Category::MoviesTV}, QStringLiteral("https://movies.mock"));
    movieProvider->m_results = {makeItem(QStringLiteral("movie_mock"), QStringLiteral("Interstellar 2014 1080p BluRay"),
                                         QStringLiteral("7777777777777777777777777777777777777777"),
                                         Category::MoviesTV)};
    orchestrator.setProviders({movieProvider});

    bool metadataResolvedFired = false;
    QString resolvedImdb;
    QList<TorrentResult> finalItems;
    QObject::connect(&orchestrator, &SearchOrchestrator::metadataResolved, [&](const MetadataInfo& info) {
        metadataResolvedFired = true;
        resolvedImdb = info.imdbId;
    });
    QObject::connect(&orchestrator, &SearchOrchestrator::providerResultsReady,
                     [&](const QString&, const QList<TorrentResult>& items) { finalItems = items; });

    AppSettings settings;
    orchestrator.startSearch(QStringLiteral("tt0816692"), Category::MoviesTV, {}, settings);
    pumpEvents(100);

    EXPECT_TRUE(metadataResolvedFired);
    EXPECT_EQ(resolvedImdb, QStringLiteral("tt0816692"));
    EXPECT_EQ(movieProvider->searchCallCount, 1);
    ASSERT_TRUE(movieProvider->lastQuery.metadata.has_value());
    EXPECT_EQ(movieProvider->lastQuery.metadata->imdbId, QStringLiteral("tt0816692"));
    EXPECT_TRUE(movieProvider->lastQuery.effectiveQuery.contains(QStringLiteral("Interstellar"), Qt::CaseInsensitive));
    ASSERT_EQ(finalItems.size(), 1);
    EXPECT_EQ(finalItems.at(0).imdbId, QStringLiteral("tt0816692"));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

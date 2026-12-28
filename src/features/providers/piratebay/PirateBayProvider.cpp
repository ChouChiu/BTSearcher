// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/piratebay/PirateBayProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

int mapCategoryToTpbCode(Category category) {
    switch (category) {
    case Category::Movies:
        return 201;
    case Category::TV:
        return 205;
    case Category::Audiobooks:
        return 102;
    case Category::Comics:
        return 602;
    case Category::Music:
        return 100;
    case Category::Software:
        return 300;
    case Category::Games:
        return 400;
    case Category::Books:
        return 601;
    case Category::All:
    case Category::Anime:
    case Category::Other:
    default:
        return 0;
    }
}

Category mapTpbCodeToCategory(int code) {
    if (code == 102) {
        return Category::Books;
    }
    if (code >= 100 && code < 200) {
        return Category::Music;
    }
    if (code == 102) {
        return Category::Audiobooks;
    }
    if (code == 602) {
        return Category::Comics;
    }
    if (code == 205 || code == 208) {
        return Category::TV;
    }
    if (code >= 200 && code < 300) {
        return Category::Movies;
    }
    if (code >= 300 && code < 400) {
        return Category::Software;
    }
    if (code >= 400 && code < 500) {
        return Category::Games;
    }
    if (code == 601 || code == 602) {
        return Category::Books;
    }
    return Category::Other;
}

bool isZeroHash(const QString& hash) {
    return std::ranges::all_of(hash, [](QChar ch) { return ch == QLatin1Char('0'); });
}

} // namespace

QString PirateBayProvider::id() const {
    return QStringLiteral("piratebay");
}

QString PirateBayProvider::displayName() const {
    return QStringLiteral("The Pirate Bay");
}

QString PirateBayProvider::defaultBaseUrl() const {
    return QStringLiteral("https://apibay.org");
}

QList<Category> PirateBayProvider::supportedCategories() const {
    return {
        Category::All,   Category::Movies, Category::TV,         Category::Anime, Category::Games,
        Category::Books, Category::Comics, Category::Audiobooks, Category::Music, Category::Software,
    };
}

bool PirateBayProvider::supportsImdbDirect() const {
    return true;
}

QString PirateBayProvider::selectSearchTerm(const SearchQuery& query) {
    if (query.metadata.has_value()) {
        QString imdb = query.metadata->imdbId.trimmed();
        if (!imdb.isEmpty()) {
            return imdb;
        }
    }
    return provider_utils::selectAsciiSearchTerm(query, 2);
}

QUrl PirateBayProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://apibay.org"));
    const QString term = selectSearchTerm(query);

    QUrl url(base + QStringLiteral("/q.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), term);
    urlQuery.addQueryItem(QStringLiteral("cat"), QString::number(mapCategoryToTpbCode(query.category)));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> PirateBayProvider::parseSearchJson(const QByteArray& rawJson,
                                                                                const QString& baseUrl) {
    Q_UNUSED(baseUrl);

    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty response from The Pirate Bay API"));
    }

    const json doc = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse The Pirate Bay JSON"));
    }
    if (!doc.is_array()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected JSON payload from The Pirate Bay API"));
    }

    if (doc.empty()) {
        return QList<TorrentResult>{};
    }

    if (doc.size() == 1 && doc[0].is_object()) {
        const json& first = doc[0];
        const QString firstId = jsonString(first, "id").trimmed();
        const QString firstName = jsonString(first, "name").trimmed();
        const QString firstHash = jsonString(first, "info_hash").trimmed();
        if (firstId == QLatin1String("0") &&
            (firstName.compare(QLatin1String("No results returned"), Qt::CaseInsensitive) == 0 ||
             isZeroHash(firstHash))) {
            return QList<TorrentResult>{};
        }
    }

    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(doc.size()));

    for (const json& obj : doc) {
        if (!obj.is_object()) {
            continue;
        }
        const QString rawId = jsonString(obj, "id").trimmed();
        const QString name = jsonString(obj, "name").trimmed();
        const QString infoHash = jsonString(obj, "info_hash").trimmed().toLower();

        if (rawId == QLatin1String("0") &&
            (name.compare(QLatin1String("No results returned"), Qt::CaseInsensitive) == 0 || isZeroHash(infoHash))) {
            continue;
        }
        if (name.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("piratebay:") + (rawId.isEmpty() ? infoHash : rawId);
        item.providerId = QStringLiteral("piratebay");
        item.providerName = QStringLiteral("The Pirate Bay");
        item.title = name;
        if (!rawId.isEmpty()) {
            item.detailUrl = QStringLiteral("https://thepiratebay.org/description.php?id=") + rawId;
        }
        if (!isZeroHash(infoHash)) {
            item.infoHash = infoHash;
            item.magnetUri = buildMagnetUri(infoHash, name);
        }

        item.sizeBytes = jsonInt64(obj, "size", -1);
        const int seeders = jsonInt(obj, "seeders", -1);
        const int leechers = jsonInt(obj, "leechers", -1);
        item.seeders = seeders >= 0 ? seeders : -1;
        item.leechers = leechers >= 0 ? leechers : -1;

        const qint64 addedEpoch = jsonInt64(obj, "added", 0);
        if (addedEpoch > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(addedEpoch, QTimeZone(0));
        }

        const int tpbCategory = jsonInt(obj, "category", 0);
        item.category = mapTpbCodeToCategory(tpbCategory);

        const QString imdb = jsonString(obj, "imdb").trimmed();
        if (!imdb.isEmpty() && imdb != QLatin1String("0")) {
            item.imdbId = imdb.toLower();
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void PirateBayProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = provider_utils::buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, options, context,
             [base, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, resp)));
                     return;
                 }

                 auto parsed = parseSearchJson(resp.body, base);
                 if (!parsed) {
                     cb(std::unexpected(parsed.error()));
                     return;
                 }

                 if (maxResults > 0 && parsed->size() > maxResults) {
                     parsed->resize(maxResults);
                 }
                 cb(std::move(*parsed));
             });
}

} // namespace btsearcher

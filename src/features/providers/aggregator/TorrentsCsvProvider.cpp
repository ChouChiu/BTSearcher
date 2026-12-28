// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/TorrentsCsvProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

Category inferCategoryFromTitle(const QString& title) {
    static const RE2 kBooksRe(
        R"((?i)(?:^|[^A-Za-z0-9])(epub|pdf|azw3|mobi|djvu|fb2|cbz|cbr|audiobook|m4b|ebook)(?:$|[^A-Za-z0-9]))");
    static const RE2 kAnimeRe(
        R"((?i)(?:^\[(?:subsplease|erai-raws|horriblesubs|judas|ember)\]|(?:^|[^A-Za-z0-9])anime(?:$|[^A-Za-z0-9])))");
    static const RE2 kGamesRe(
        R"((?i)(?:^|[^A-Za-z0-9])(fitgirl|dodi|repack|codex|rune|tenoke|elamigos|gog|skidrow|plaza|nsp|xci|ps4|ps5)(?:$|[^A-Za-z0-9]))");
    static const RE2 kMusicRe(
        R"((?i)(?:^|[^A-Za-z0-9])(flac|mp3|320kbps|discography|ost|soundtrack|alac|vinyl)(?:$|[^A-Za-z0-9]))");
    static const RE2 kMoviesTvRe(
        R"((?i)(?:^|[^A-Za-z0-9])(2160p|1080p|720p|480p|bluray|bdrip|web-dl|webrip|hdtv|remux|s\d{2}e\d{2})(?:$|[^A-Za-z0-9]))");
    static const RE2 kSoftwareRe(
        R"((?i)(?:^|[^A-Za-z0-9])(windows|macos|linux|ubuntu|debian|android|apk|portable|x64|amd64|iso|keygen|patch)(?:$|[^A-Za-z0-9]))");

    const std::string utf8Title = title.toStdString();
    if (RE2::PartialMatch(utf8Title, kBooksRe)) {
        return Category::Books;
    }
    if (RE2::PartialMatch(utf8Title, kAnimeRe)) {
        return Category::Anime;
    }
    if (RE2::PartialMatch(utf8Title, kGamesRe)) {
        return Category::Games;
    }
    if (RE2::PartialMatch(utf8Title, kMoviesTvRe)) {
        return Category::Movies;
    }
    if (RE2::PartialMatch(utf8Title, kMusicRe)) {
        return Category::Music;
    }
    if (RE2::PartialMatch(utf8Title, kSoftwareRe)) {
        return Category::Software;
    }
    return Category::Other;
}

QString sanitizeTsQuery(const QString& raw) {
    static const RE2 kTsQueryMetaRe(R"([:&|!()'"<>*\\/;?=]+)");
    std::string cleaned = raw.toStdString();
    RE2::GlobalReplace(&cleaned, kTsQueryMetaRe, " ");
    return QString::fromStdString(cleaned).simplified();
}

} // namespace

QString TorrentsCsvProvider::id() const {
    return QStringLiteral("torrents_csv");
}

QString TorrentsCsvProvider::displayName() const {
    return QStringLiteral("Torrents-CSV");
}

QString TorrentsCsvProvider::defaultBaseUrl() const {
    return QStringLiteral("https://torrents-csv.com");
}

QList<Category> TorrentsCsvProvider::supportedCategories() const {
    return {
        Category::All,   Category::Movies, Category::TV,       Category::Books,
        Category::Games, Category::Music,  Category::Software, Category::Anime,
    };
}

QUrl TorrentsCsvProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString sanitized = sanitizeTsQuery(query.queryText());
    if (sanitized.isEmpty()) {
        return {};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://torrents-csv.com"));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;

    QUrl url(base + QStringLiteral("/service/search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), sanitized);
    urlQuery.addQueryItem(QStringLiteral("size"), QString::number(limit));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> TorrentsCsvProvider::parseSearchJson(const QByteArray& rawJson,
                                                                                  const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty response from Torrents-CSV"));
    }

    const json doc = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse Torrents-CSV JSON"));
    }
    if (!doc.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected JSON payload from Torrents-CSV"));
    }

    const auto torrentsIt = doc.find("torrents");
    if (torrentsIt == doc.end() || !torrentsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://torrents-csv.com"));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(torrentsIt->size()));

    for (const json& obj : *torrentsIt) {
        if (!obj.is_object()) {
            continue;
        }

        const QString infoHash = jsonString(obj, "infohash").trimmed().toLower();
        const QString name = jsonString(obj, "name").trimmed();
        const QString rawId = jsonString(obj, "id").trimmed();
        if (name.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("torrents_csv:") + (!infoHash.isEmpty() ? infoHash : rawId);
        item.providerId = QStringLiteral("torrents_csv");
        item.providerName = QStringLiteral("Torrents-CSV");
        item.title = name;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, name);
        if (!infoHash.isEmpty()) {
            item.detailUrl = base + QStringLiteral("/#/search/torrent/") + infoHash + QStringLiteral("/1");
        }
        item.category = inferCategoryFromTitle(name);
        item.sizeBytes = jsonInt64(obj, "size_bytes", -1);
        const int seeders = jsonInt(obj, "seeders", -1);
        const int leechers = jsonInt(obj, "leechers", -1);
        item.seeders = seeders >= 0 ? seeders : -1;
        item.leechers = leechers >= 0 ? leechers : -1;

        const qint64 createdUnix = jsonInt64(obj, "created_unix", 0);
        if (createdUnix > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(createdUnix, QTimeZone(0));
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void TorrentsCsvProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                                 SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config);
    const Category requestedCategory = query.category;
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, options, context,
             [base, requestedCategory, maxResults, providerDisplayName,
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

                 if (requestedCategory != Category::All) {
                     for (TorrentResult& item : *parsed) {
                         if (item.category == Category::Other) {
                             item.category = requestedCategory;
                         }
                     }
                 }

                 if (maxResults > 0 && parsed->size() > maxResults) {
                     parsed->resize(maxResults);
                 }
                 cb(std::move(*parsed));
             });
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/InternetArchiveProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString mediatypeClauseForCategory(Category category) {
    switch (category) {
    case Category::Books:
    case Category::Comics:
        return QStringLiteral("mediatype:texts");
    case Category::Movies:
    case Category::TV:
        return QStringLiteral("mediatype:movies");
    case Category::Audiobooks:
        return QStringLiteral("mediatype:audio");
    case Category::Datasets:
        return QStringLiteral("mediatype:data");
    case Category::Music:
        return QStringLiteral("(mediatype:audio OR mediatype:etree)");
    case Category::Games:
    case Category::Software:
        return QStringLiteral("mediatype:software");
    case Category::All:
    case Category::Anime:
    case Category::Other:
        return {};
    }
    return {};
}

Category mapMediatypeToCategory(const QString& mediatype) {
    const QString lower = mediatype.trimmed().toLower();
    if (lower == QLatin1String("texts")) {
        return Category::Books;
    }
    if (lower == QLatin1String("movies")) {
        return Category::Movies;
    }
    if (lower == QLatin1String("data")) {
        return Category::Datasets;
    }
    if (lower == QLatin1String("audio") || lower == QLatin1String("etree")) {
        return Category::Music;
    }
    if (lower == QLatin1String("software")) {
        return Category::Software;
    }
    return Category::Other;
}

QString extractStringOrArray(const json& obj, std::string_view key, const QString& separator = QStringLiteral(", ")) {
    if (!obj.is_object()) {
        return {};
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return {};
    }
    if (it->is_string()) {
        return jsonString(*it).trimmed();
    }
    if (it->is_array()) {
        QStringList parts;
        for (const json& elem : *it) {
            const QString s = jsonString(elem).trimmed();
            if (!s.isEmpty()) {
                parts.append(s);
            }
        }
        return parts.join(separator);
    }
    return {};
}

double parseScaledRating(const json& obj, std::string_view key) {
    const double raw = jsonDouble(obj, key, -1.0);
    if (raw < 0.0) {
        return -1.0;
    }
    return std::clamp(raw * 2.0, 0.0, 10.0);
}

QDateTime parseArchiveDate(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODate);
    if (dt.isValid()) {
        if (dt.timeSpec() == Qt::LocalTime) {
            return QDateTime(dt.date(), dt.time(), QTimeZone(0));
        }
        return dt.toUTC();
    }

    const QDate dateOnly = QDate::fromString(trimmed, Qt::ISODate);
    if (dateOnly.isValid()) {
        return QDateTime(dateOnly, QTime(0, 0), QTimeZone(0));
    }

    static const RE2 kYearRe(R"(^(1\d{3}|20\d{2})$)");
    std::string cap;
    if (RE2::FullMatch(trimmed.toStdString(), kYearRe, &cap)) {
        return QDateTime(QDate(QString::fromStdString(cap).toInt(), 1, 1), QTime(0, 0), QTimeZone(0));
    }

    return {};
}

QString sanitizeSolrKeyword(const QString& raw) {
    static const RE2 kSolrMetaRe(R"([:+\-&|!(){}\[\]^"~*?\\/]+)");
    std::string cleaned = raw.toStdString();
    RE2::GlobalReplace(&cleaned, kSolrMetaRe, " ");
    return QString::fromStdString(cleaned).simplified();
}

} // namespace

QString InternetArchiveProvider::id() const {
    return QString::fromLatin1(kId);
}

QString InternetArchiveProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString InternetArchiveProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> InternetArchiveProvider::supportedCategories() const {
    return {
        Category::Books, Category::Comics, Category::Audiobooks, Category::Movies,   Category::TV,
        Category::Music, Category::Games,  Category::Software,   Category::Datasets,
    };
}

bool InternetArchiveProvider::supportsIsbnDirect() const {
    return true;
}

QUrl InternetArchiveProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    QString baseClause;
    if (query.metadata.has_value() && !query.metadata->isbn.trimmed().isEmpty()) {
        baseClause = QStringLiteral("isbn:") + query.metadata->isbn.trimmed();
    } else {
        baseClause = sanitizeSolrKeyword(query.queryText());
    }

    if (baseClause.isEmpty()) {
        return {};
    }

    QString solrQuery = baseClause;
    if (query.category != Category::All) {
        const QString mediaClause = mediatypeClauseForCategory(query.category);
        if (!mediaClause.isEmpty()) {
            const bool needsParens = baseClause.contains(QLatin1Char(' '));
            solrQuery = needsParens ? QStringLiteral("%1 AND (%2)").arg(mediaClause, baseClause)
                                    : QStringLiteral("%1 AND %2").arg(mediaClause, baseClause);
        }
    }

    const int requestedRows = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;

    const QString effectiveBase = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(effectiveBase + QStringLiteral("/advancedsearch.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), solrQuery);
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("identifier"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("title"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("creator"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("date"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("mediatype"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("item_size"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("downloads"));
    urlQuery.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("avg_rating"));
    urlQuery.addQueryItem(QStringLiteral("sort[]"), QStringLiteral("downloads desc"));
    urlQuery.addQueryItem(QStringLiteral("rows"), QString::number(requestedRows));
    urlQuery.addQueryItem(QStringLiteral("output"), QStringLiteral("json"));
    url.setQuery(urlQuery);
    return url;
}

void InternetArchiveProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                     QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString baseUrl = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, baseUrl);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, provider_utils::buildRequestOptions(config), context,
             [baseUrl, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, *resp)));
                     return;
                 }

                 auto parsed = parseSearchJson(resp->body, baseUrl);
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

std::expected<QList<TorrentResult>, QString> InternetArchiveProvider::parseSearchJson(const QByteArray& rawJson,
                                                                                      const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty JSON response from Internet Archive"));
    }

    const json root = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (root.is_discarded()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse Internet Archive JSON"));
    }
    if (!root.is_object()) {
        return std::unexpected(QCoreApplication::translate(
            "btsearcher::Providers", "Unexpected Internet Archive JSON payload: expected object"));
    }

    const auto responseIt = root.find("response");
    if (responseIt == root.end() || !responseIt->is_object()) {
        return std::unexpected(QCoreApplication::translate(
            "btsearcher::Providers", "Unexpected Internet Archive JSON payload: missing 'response' object"));
    }

    const auto docsIt = responseIt->find("docs");
    if (docsIt == responseIt->end() || !docsIt->is_array()) {
        return std::unexpected(QCoreApplication::translate(
            "btsearcher::Providers", "Unexpected Internet Archive JSON payload: missing 'response.docs' array"));
    }

    const QString effectiveBase = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));

    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(docsIt->size()));

    for (const json& item : *docsIt) {
        if (!item.is_object()) {
            continue;
        }

        const QString identifier = jsonString(item, "identifier").trimmed();
        if (identifier.isEmpty()) {
            continue;
        }

        QString title = extractStringOrArray(item, "title", QStringLiteral(" — "));
        if (title.isEmpty()) {
            title = identifier;
        }

        const QString creator = extractStringOrArray(item, "creator");
        const QString mediatype = jsonString(item, "mediatype").trimmed();
        const QString encodedId = QString::fromLatin1(QUrl::toPercentEncoding(identifier));

        TorrentResult result;
        result.id = QStringLiteral("archive_org:") + identifier;
        result.providerId = QString::fromLatin1(kId);
        result.providerName = QString::fromLatin1(kDisplayName);
        result.title = title;
        result.detailUrl = effectiveBase + QStringLiteral("/details/") + encodedId;
        result.torrentDownloadUrl = effectiveBase + QStringLiteral("/download/") + encodedId + QLatin1Char('/') +
                                    encodedId + QStringLiteral("_archive.torrent");
        result.category = mapMediatypeToCategory(mediatype);
        if (const auto sizeIt = item.find("item_size"); sizeIt != item.end()) {
            result.sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
        }
        result.uploadTime = parseArchiveDate(jsonString(item, "date"));
        result.rating = parseScaledRating(item, "avg_rating");

        if (!creator.isEmpty()) {
            result.overview = creator;
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/InternetArchiveProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& raw, const QString& fallback) {
    QString base = raw.trimmed();
    if (base.isEmpty()) {
        base = fallback;
    }
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    return base;
}

RequestOptions buildRequestOptions(const SiteConfig& config) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    return options;
}

QString formatHttpError(const QString& providerName, const HttpResponse& response) {
    if (response.isCloudflareOrBlocked) {
        return QStringLiteral("%1 request blocked or Cloudflare challenge (HTTP %2)")
            .arg(providerName)
            .arg(response.statusCode);
    }
    if (!response.errorString.isEmpty()) {
        return QStringLiteral("%1 request failed: %2").arg(providerName, response.errorString);
    }
    return QStringLiteral("%1 returned HTTP %2").arg(providerName).arg(response.statusCode);
}

QString mediatypeForCategory(Category category) {
    switch (category) {
    case Category::Books:
        return QStringLiteral("texts");
    case Category::MoviesTV:
        return QStringLiteral("movies");
    case Category::Music:
        return QStringLiteral("audio");
    case Category::Games:
    case Category::Software:
        return QStringLiteral("software");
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
        return Category::MoviesTV;
    }
    if (lower == QLatin1String("audio") || lower == QLatin1String("etree")) {
        return Category::Music;
    }
    if (lower == QLatin1String("software")) {
        return Category::Software;
    }
    return Category::Other;
}

QString extractStringOrArray(const QJsonValue& value, const QString& separator = QStringLiteral(", ")) {
    if (value.isString()) {
        return value.toString().trimmed();
    }
    if (value.isArray()) {
        QStringList parts;
        const QJsonArray arr = value.toArray();
        for (const auto elem : arr) {
            const QString s = elem.toString().trimmed();
            if (!s.isEmpty()) {
                parts.append(s);
            }
        }
        return parts.join(separator);
    }
    return {};
}

qint64 parseSizeValue(const QJsonValue& value) {
    if (value.isDouble()) {
        const double d = value.toDouble(-1.0);
        return d >= 0.0 ? static_cast<qint64>(d) : -1;
    }
    if (value.isString()) {
        const QString s = value.toString().trimmed();
        bool ok = false;
        const qint64 direct = s.toLongLong(&ok);
        if (ok && direct >= 0) {
            return direct;
        }
        return ReleaseMetadataParser::parseSizeToBytes(s);
    }
    return -1;
}

double parseScaledRating(const QJsonValue& value) {
    double raw = -1.0;
    if (value.isDouble()) {
        raw = value.toDouble(-1.0);
    } else if (value.isString()) {
        bool ok = false;
        const double parsed = value.toString().trimmed().toDouble(&ok);
        if (ok) {
            raw = parsed;
        }
    }
    if (raw < 0.0) {
        return -1.0;
    }
    // Internet Archive avg_rating is on a 0..5 scale; normalize to 0..10.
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
            return QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
        }
        return dt.toUTC();
    }

    const QDate dateOnly = QDate::fromString(trimmed, Qt::ISODate);
    if (dateOnly.isValid()) {
        return QDateTime(dateOnly, QTime(0, 0), QTimeZone::UTC);
    }

    static const QRegularExpression kYearRe(QStringLiteral(R"(^(1\d{3}|20\d{2})$)"));
    if (const auto m = kYearRe.match(trimmed); m.hasMatch()) {
        return QDateTime(QDate(m.captured(1).toInt(), 1, 1), QTime(0, 0), QTimeZone::UTC);
    }

    return {};
}

QString sanitizeSolrKeyword(const QString& raw) {
    static const QRegularExpression kSolrMetaRe(QStringLiteral(R"([:+\-&|!(){}\[\]^"~*?\\/]+)"));
    QString cleaned = raw;
    cleaned.replace(kSolrMetaRe, QStringLiteral(" "));
    return cleaned.simplified();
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
        Category::All, Category::Books, Category::MoviesTV, Category::Music, Category::Games, Category::Software,
    };
}

bool InternetArchiveProvider::requiresAuth() const {
    return false;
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
        const QString mediatype = mediatypeForCategory(query.category);
        if (!mediatype.isEmpty()) {
            const bool needsParens = baseClause.contains(QLatin1Char(' '));
            solrQuery = needsParens ? QStringLiteral("mediatype:%1 AND (%2)").arg(mediatype, baseClause)
                                    : QStringLiteral("mediatype:%1 AND %2").arg(mediatype, baseClause);
        }
    }

    const int requestedRows = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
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

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, baseUrl);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, buildRequestOptions(config), context,
             [baseUrl, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(formatHttpError(providerDisplayName, *resp)));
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

void InternetArchiveProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                             QObject* context, DetailCallback callback) {
    Q_UNUSED(config)
    Q_UNUSED(http)
    Q_UNUSED(context)

    if (!callback) {
        return;
    }
    callback(item);
}

std::expected<QList<TorrentResult>, QString> InternetArchiveProvider::parseSearchJson(const QByteArray& json,
                                                                                      const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from Internet Archive"));
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(
            QStringLiteral("Failed to parse Internet Archive JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected Internet Archive JSON payload: expected object"));
    }

    const QJsonObject root = doc.object();
    const QJsonValue responseVal = root.value(QStringLiteral("response"));
    if (!responseVal.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected Internet Archive JSON payload: missing 'response' object"));
    }

    const QJsonValue docsVal = responseVal.toObject().value(QStringLiteral("docs"));
    if (!docsVal.isArray()) {
        return std::unexpected(
            QStringLiteral("Unexpected Internet Archive JSON payload: missing 'response.docs' array"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QJsonArray docs = docsVal.toArray();

    QList<TorrentResult> results;
    results.reserve(docs.size());

    for (const auto val : docs) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject item = val.toObject();

        const QString identifier = item.value(QStringLiteral("identifier")).toString().trimmed();
        if (identifier.isEmpty()) {
            continue;
        }

        QString title = extractStringOrArray(item.value(QStringLiteral("title")), QStringLiteral(" — "));
        if (title.isEmpty()) {
            title = identifier;
        }

        const QString creator = extractStringOrArray(item.value(QStringLiteral("creator")));
        const QString mediatype = item.value(QStringLiteral("mediatype")).toString().trimmed();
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
        result.sizeBytes = parseSizeValue(item.value(QStringLiteral("item_size")));
        result.uploadTime = parseArchiveDate(item.value(QStringLiteral("date")).toString());
        result.rating = parseScaledRating(item.value(QStringLiteral("avg_rating")));

        if (!creator.isEmpty()) {
            result.overview = creator;
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

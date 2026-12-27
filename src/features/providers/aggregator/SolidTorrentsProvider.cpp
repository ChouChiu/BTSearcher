// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/SolidTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>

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

void appendUniqueTag(QStringList& tags, const QString& tag) {
    const QString trimmed = tag.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : tags) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    tags.append(trimmed);
}

QString categoryParamForSolidTorrents(const SearchQuery& query) {
    switch (query.category) {
    case Category::MoviesTV:
        if (query.metadata.has_value()) {
            if (query.metadata->idType == MetadataIdType::TmdbTv) {
                return QStringLiteral("3");
            }
            if (query.metadata->idType == MetadataIdType::TmdbMovie) {
                return QStringLiteral("2");
            }
        }
        return {};
    case Category::Anime:
        return QStringLiteral("4");
    case Category::Software:
        return QStringLiteral("5");
    case Category::Games:
        return QStringLiteral("6");
    case Category::Music:
        return QStringLiteral("7");
    case Category::Books:
        return QStringLiteral("9");
    case Category::All:
    case Category::Other:
        return {};
    }
    return {};
}

Category mapSolidTorrentsCategory(const QJsonValue& categoryVal) {
    int catNum = -1;
    if (categoryVal.isDouble()) {
        catNum = categoryVal.toInt(-1);
    } else if (categoryVal.isString()) {
        bool ok = false;
        const int parsed = categoryVal.toString().trimmed().toInt(&ok);
        if (ok) {
            catNum = parsed;
        }
    }

    switch (catNum) {
    case 2: // Movies
    case 3: // TV
        return Category::MoviesTV;
    case 4: // Anime
        return Category::Anime;
    case 5: // Software / Apps
        return Category::Software;
    case 6: // Games
        return Category::Games;
    case 7: // Music / Audio
        return Category::Music;
    case 8: // Audiobooks
    case 9: // Ebooks / Books
        return Category::Books;
    case 1:  // Other / Misc
    case 10: // XXX
        return Category::Other;
    default:
        break;
    }

    if (categoryVal.isString()) {
        const QString lower = categoryVal.toString().trimmed().toLower();
        if (lower.contains(QLatin1String("anime"))) {
            return Category::Anime;
        }
        if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("tv")) ||
            lower.contains(QLatin1String("video")) || lower.contains(QLatin1String("film"))) {
            return Category::MoviesTV;
        }
        if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook")) ||
            lower.contains(QLatin1String("comic"))) {
            return Category::Books;
        }
        if (lower.contains(QLatin1String("game"))) {
            return Category::Games;
        }
        if (lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio"))) {
            return Category::Music;
        }
        if (lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app")) ||
            lower.contains(QLatin1String("pc"))) {
            return Category::Software;
        }
    }

    return Category::Other;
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

int parseIntValue(const QJsonValue& value, int fallback = -1) {
    if (value.isDouble()) {
        return value.toInt(fallback);
    }
    if (value.isString()) {
        bool ok = false;
        const int parsed = value.toString().trimmed().toInt(&ok);
        return ok ? parsed : fallback;
    }
    return fallback;
}

QDateTime parseIsoUtc(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (!dt.isValid()) {
        return {};
    }
    if (dt.timeSpec() == Qt::LocalTime) {
        return QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
    }
    return dt.toUTC();
}

} // namespace

QString SolidTorrentsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString SolidTorrentsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString SolidTorrentsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> SolidTorrentsProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Books, Category::Games,
        Category::Music, Category::Software, Category::Anime,
    };
}

bool SolidTorrentsProvider::requiresAuth() const {
    return false;
}

void SolidTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                   QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    QUrl url(baseUrl + QStringLiteral("/api/v1/search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), term);
    urlQuery.addQueryItem(QStringLiteral("sort"), QStringLiteral("seeders"));

    const QString catParam = categoryParamForSolidTorrents(query);
    if (!catParam.isEmpty()) {
        urlQuery.addQueryItem(QStringLiteral("category"), catParam);
    }
    url.setQuery(urlQuery);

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

void SolidTorrentsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                           QObject* context, DetailCallback callback) {
    Q_UNUSED(config)
    Q_UNUSED(http)
    Q_UNUSED(context)

    if (!callback) {
        return;
    }

    TorrentResult resolved = item;
    if (resolved.magnetUri.isEmpty() && !resolved.infoHash.isEmpty()) {
        resolved.magnetUri = buildMagnetUri(resolved.infoHash, resolved.title);
    }
    callback(std::move(resolved));
}

std::expected<QList<TorrentResult>, QString> SolidTorrentsProvider::parseSearchJson(const QByteArray& json,
                                                                                    const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from SolidTorrents"));
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse SolidTorrents JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected SolidTorrents JSON payload: expected object"));
    }

    const QJsonObject root = doc.object();
    const QJsonValue resultsVal = root.value(QStringLiteral("results"));
    if (!resultsVal.isArray()) {
        const QString errMsg = root.value(QStringLiteral("error")).toString().trimmed();
        if (!errMsg.isEmpty()) {
            return std::unexpected(QStringLiteral("SolidTorrents API error: %1").arg(errMsg));
        }
        return std::unexpected(QStringLiteral("Unexpected SolidTorrents JSON payload: missing 'results' array"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QJsonArray items = resultsVal.toArray();

    QList<TorrentResult> results;
    results.reserve(items.size());

    for (const auto val : items) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();

        const QString title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString itemId = obj.value(QStringLiteral("id")).toString().trimmed();
        const QString infoHash = obj.value(QStringLiteral("infohash")).toString().trimmed().toLower();

        QDateTime uploadTime = parseIsoUtc(obj.value(QStringLiteral("createdAt")).toString());
        if (!uploadTime.isValid()) {
            uploadTime = parseIsoUtc(obj.value(QStringLiteral("updatedAt")).toString());
        }

        TorrentResult result;
        if (!itemId.isEmpty()) {
            result.id = QStringLiteral("solidtorrents:") + itemId;
            result.detailUrl = effectiveBase + QStringLiteral("/torrents/") + itemId;
        } else if (!infoHash.isEmpty()) {
            result.id = QStringLiteral("solidtorrents:") + infoHash;
        } else {
            result.id = QStringLiteral("solidtorrents:") + title;
        }

        result.providerId = QString::fromLatin1(kId);
        result.providerName = QString::fromLatin1(kDisplayName);
        result.title = title;
        result.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            result.magnetUri = buildMagnetUri(infoHash, title);
        }
        result.category = mapSolidTorrentsCategory(obj.value(QStringLiteral("category")));
        result.sizeBytes = parseSizeValue(obj.value(QStringLiteral("size")));
        result.seeders = parseIntValue(obj.value(QStringLiteral("seeders")), -1);
        result.leechers = parseIntValue(obj.value(QStringLiteral("leechers")), -1);
        result.uploadTime = uploadTime;

        if (obj.value(QStringLiteral("verified")).toBool(false)) {
            appendUniqueTag(result.extraTags, QStringLiteral("Verified"));
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

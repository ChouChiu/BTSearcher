// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/KnabenProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>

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

QString resolveUrl(const QString& baseUrl, const QString& href) {
    QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (baseUrl.isEmpty()) {
        return trimmed;
    }
    return QUrl(baseUrl + QLatin1Char('/')).resolved(QUrl(trimmed)).toString();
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

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QJsonArray categoryFilterForKnaben(Category category) {
    switch (category) {
    case Category::MoviesTV:
        return QJsonArray{2000000, 3000000};
    case Category::Books:
        return QJsonArray{9000000};
    case Category::Games:
        return QJsonArray{4001000, 7000000};
    case Category::Music:
        return QJsonArray{1000000};
    case Category::Software:
        return QJsonArray{4002000, 4003000, 4004000};
    case Category::Anime:
        return QJsonArray{6000000};
    case Category::All:
    case Category::Other:
        return {};
    }
    return {};
}

Category mapSingleKnabenCategoryId(int catId) {
    if (catId >= 6000000 && catId < 7000000) {
        return Category::Anime;
    }
    if (catId >= 2000000 && catId < 4000000) {
        return Category::MoviesTV;
    }
    if (catId >= 9000000 && catId < 10000000) {
        return Category::Books;
    }
    if ((catId >= 4001000 && catId < 4002000) || (catId >= 7000000 && catId < 8000000)) {
        return Category::Games;
    }
    if (catId >= 4000000 && catId < 5000000) {
        return Category::Software;
    }
    if (catId == 1003000) {
        return Category::Books;
    }
    if (catId >= 1000000 && catId < 2000000) {
        return Category::Music;
    }
    // Also tolerate standard Torznab 4-digit category IDs if returned
    if (catId == 5070) {
        return Category::Anime;
    }
    if (catId == 4050 || (catId >= 1000 && catId < 2000)) {
        return Category::Games;
    }
    if (catId >= 7000 && catId < 8000) {
        return Category::Books;
    }
    if ((catId >= 2000 && catId < 3000) || (catId >= 5000 && catId < 6000)) {
        return Category::MoviesTV;
    }
    if (catId >= 3000 && catId < 4000) {
        return Category::Music;
    }
    if (catId >= 4000 && catId < 5000) {
        return Category::Software;
    }
    return Category::Other;
}

Category mapKnabenCategory(const QJsonValue& categoryIdVal, const QString& categoryName) {
    QList<int> ids;
    if (categoryIdVal.isArray()) {
        const QJsonArray arr = categoryIdVal.toArray();
        for (const auto elem : arr) {
            if (elem.isDouble()) {
                ids.append(elem.toInt());
            } else if (elem.isString()) {
                bool ok = false;
                const int parsed = elem.toString().toInt(&ok);
                if (ok) {
                    ids.append(parsed);
                }
            }
        }
    } else if (categoryIdVal.isDouble()) {
        ids.append(categoryIdVal.toInt());
    } else if (categoryIdVal.isString()) {
        bool ok = false;
        const int parsed = categoryIdVal.toString().toInt(&ok);
        if (ok) {
            ids.append(parsed);
        }
    }

    // Prefer more specific categories (e.g. 4001000 PC Games over 4000000 PC, 6000000 Anime over TV).
    Category fallback = Category::Other;
    for (int catId : ids) {
        const Category mapped = mapSingleKnabenCategoryId(catId);
        if (mapped == Category::Anime || mapped == Category::Games || mapped == Category::Books) {
            return mapped;
        }
        if (mapped != Category::Other && fallback == Category::Other) {
            fallback = mapped;
        }
    }
    if (fallback != Category::Other) {
        return fallback;
    }

    const QString lower = categoryName.trimmed().toLower();
    if (lower.isEmpty()) {
        return Category::Other;
    }
    if (lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("tv")) ||
        lower.contains(QLatin1String("film")) || lower.contains(QLatin1String("video")) ||
        lower.contains(QLatin1String("series"))) {
        return Category::MoviesTV;
    }
    if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook")) ||
        lower.contains(QLatin1String("comic")) || lower.contains(QLatin1String("manga"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("game")) || lower.contains(QLatin1String("console"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio")) ||
        lower.contains(QLatin1String("flac")) || lower.contains(QLatin1String("mp3"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app")) ||
        lower.contains(QLatin1String("pc")) || lower.contains(QLatin1String("mac")) ||
        lower.contains(QLatin1String("linux")) || lower.contains(QLatin1String("unix"))) {
        return Category::Software;
    }
    return Category::Other;
}

qint64 parseBytesValue(const QJsonValue& value) {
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

} // namespace

QString KnabenProvider::id() const {
    return QString::fromLatin1(kId);
}

QString KnabenProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString KnabenProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> KnabenProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Books, Category::Games,
        Category::Music, Category::Software, Category::Anime,
    };
}

bool KnabenProvider::requiresAuth() const {
    return false;
}

bool KnabenProvider::supportsImdbDirect() const {
    return true;
}

void KnabenProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
    if (!callback) {
        return;
    }

    QString term = query.queryText().trimmed();
    if (term.isEmpty() && query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        term = query.metadata->imdbId.trimmed();
    }
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url(baseUrl + QStringLiteral("/v1"));

    const int requestedSize = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 300) : 50;

    QJsonObject payload;
    payload.insert(QStringLiteral("search_type"), QStringLiteral("100%"));
    payload.insert(QStringLiteral("search_field"), QStringLiteral("title"));
    payload.insert(QStringLiteral("query"), term);
    payload.insert(QStringLiteral("order_by"), QStringLiteral("seeders"));
    payload.insert(QStringLiteral("order_direction"), QStringLiteral("desc"));
    payload.insert(QStringLiteral("from"), 0);
    payload.insert(QStringLiteral("size"), requestedSize);
    payload.insert(QStringLiteral("hide_unsafe"), true);

    if (query.category != Category::All) {
        const QJsonArray cats = categoryFilterForKnaben(query.category);
        if (!cats.isEmpty()) {
            payload.insert(QStringLiteral("categories"), cats);
        }
    }

    const QByteArray jsonBody = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.postJson(url, jsonBody, buildRequestOptions(config), context,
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

void KnabenProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> KnabenProvider::parseSearchJson(const QByteArray& json,
                                                                             const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from Knaben"));
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse Knaben JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected Knaben JSON payload: expected object"));
    }

    const QJsonObject root = doc.object();
    const QJsonValue hitsVal = root.value(QStringLiteral("hits"));
    if (!hitsVal.isArray()) {
        return std::unexpected(QStringLiteral("Unexpected Knaben JSON payload: missing 'hits' array"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QJsonArray hits = hitsVal.toArray();

    QList<TorrentResult> results;
    results.reserve(hits.size());

    for (const auto val : hits) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject hit = val.toObject();

        const QString title = hit.value(QStringLiteral("title")).toString().trimmed();
        if (title.isEmpty()) {
            continue;
        }

        QString infoHash = hit.value(QStringLiteral("hash")).toString().trimmed().toLower();
        QString magnetUri = hit.value(QStringLiteral("magnetUrl")).toString().trimmed();
        const QString link = hit.value(QStringLiteral("link")).toString().trimmed();
        const QString details = hit.value(QStringLiteral("details")).toString().trimmed();

        if (magnetUri.isEmpty() && link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            magnetUri = link;
        }
        if (infoHash.isEmpty() && !magnetUri.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUri);
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        QString detailUrl;
        QString torrentDownloadUrl;
        if (!details.isEmpty()) {
            detailUrl = resolveUrl(effectiveBase, details);
        }
        if (!link.isEmpty() && !link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            const QString resolvedLink = resolveUrl(effectiveBase, link);
            if (link.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                link.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive)) {
                torrentDownloadUrl = resolvedLink;
            }
            if (detailUrl.isEmpty()) {
                detailUrl = resolvedLink;
            } else if (torrentDownloadUrl.isEmpty() && resolvedLink != detailUrl) {
                torrentDownloadUrl = resolvedLink;
            }
        }

        qint64 sizeBytes = parseBytesValue(hit.value(QStringLiteral("bytes")));
        if (sizeBytes < 0) {
            sizeBytes = parseBytesValue(hit.value(QStringLiteral("size")));
        }

        const int seeders = parseIntValue(hit.value(QStringLiteral("seeders")), -1);
        const int leechers = parseIntValue(hit.value(QStringLiteral("peers")), -1);

        QDateTime uploadTime;
        const QString dateStr = hit.value(QStringLiteral("date")).toString().trimmed();
        if (!dateStr.isEmpty()) {
            uploadTime = QDateTime::fromString(dateStr, Qt::ISODate);
            if (uploadTime.isValid()) {
                if (uploadTime.timeSpec() == Qt::LocalTime) {
                    uploadTime = QDateTime(uploadTime.date(), uploadTime.time(), QTimeZone::UTC);
                } else {
                    uploadTime = uploadTime.toUTC();
                }
            }
        }

        const QString categoryStr = hit.value(QStringLiteral("category")).toString();
        const Category category = mapKnabenCategory(hit.value(QStringLiteral("categoryId")), categoryStr);

        const QString cachedOrigin = hit.value(QStringLiteral("cachedOrigin")).toString().trimmed();

        TorrentResult result;
        const QString hitId = hit.value(QStringLiteral("id")).toString().trimmed();
        if (!infoHash.isEmpty()) {
            result.id = QStringLiteral("knaben:") + infoHash;
        } else if (!hitId.isEmpty()) {
            result.id = QStringLiteral("knaben:") + hitId;
        } else if (!detailUrl.isEmpty()) {
            result.id = QStringLiteral("knaben:") + detailUrl;
        } else {
            result.id = QStringLiteral("knaben:") + title;
        }

        result.providerId = QString::fromLatin1(kId);
        result.providerName = cachedOrigin.isEmpty()
                                  ? QString::fromLatin1(kDisplayName)
                                  : QStringLiteral("%1 (%2)").arg(QString::fromLatin1(kDisplayName), cachedOrigin);
        result.title = title;
        result.detailUrl = detailUrl;
        result.magnetUri = magnetUri;
        result.torrentDownloadUrl = torrentDownloadUrl;
        result.infoHash = infoHash;
        result.category = category;
        result.sizeBytes = sizeBytes;
        result.seeders = seeders;
        result.leechers = leechers;
        result.uploadTime = uploadTime;

        if (!cachedOrigin.isEmpty()) {
            appendUniqueTag(result.extraTags, cachedOrigin);
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/yts/YtsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QStringList>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& baseUrl, const QString& fallback) {
    QString url = baseUrl.trimmed();
    if (url.isEmpty()) {
        url = fallback;
    }
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

RequestOptions buildRequestOptions(const SiteConfig& config) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    return options;
}

QString formatYtsTypeLabel(const QString& rawType) {
    const QString lower = rawType.trimmed().toLower();
    if (lower == QLatin1String("bluray")) {
        return QStringLiteral("BluRay");
    }
    if (lower == QLatin1String("web")) {
        return QStringLiteral("WEB-DL");
    }
    return rawType.trimmed();
}

} // namespace

QString YtsProvider::id() const {
    return QStringLiteral("yts");
}

QString YtsProvider::displayName() const {
    return QStringLiteral("YTS");
}

QString YtsProvider::defaultBaseUrl() const {
    return QStringLiteral("https://yts.mx");
}

QList<Category> YtsProvider::supportedCategories() const {
    return {Category::MoviesTV};
}

bool YtsProvider::requiresAuth() const {
    return false;
}

bool YtsProvider::supportsImdbDirect() const {
    return true;
}

QUrl YtsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://yts.mx"));
    QString term;
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        term = query.metadata->imdbId.trimmed();
    } else {
        term = query.queryText().trimmed();
    }

    const int limit = query.maxResultsPerProvider > 0
        ? std::clamp(query.maxResultsPerProvider, 1, 50)
        : 50;

    QUrl url(base + QStringLiteral("/api/v2/list_movies.json"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("query_term"), term);
    urlQuery.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    urlQuery.addQueryItem(QStringLiteral("sort_by"), QStringLiteral("seeds"));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> YtsProvider::parseSearchJson(
    const QByteArray& json,
    const QString& baseUrl
) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from YTS API"));
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(
            QStringLiteral("Failed to parse YTS JSON: %1").arg(parseError.errorString())
        );
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from YTS API"));
    }

    const QJsonObject root = doc.object();
    const QString status = root.value(QLatin1String("status")).toString().trimmed().toLower();
    if (!status.isEmpty() && status != QLatin1String("ok")) {
        const QString statusMessage = root.value(QLatin1String("status_message")).toString().trimmed();
        return std::unexpected(
            statusMessage.isEmpty()
                ? QStringLiteral("YTS API returned status: %1").arg(status)
                : QStringLiteral("YTS API error: %1").arg(statusMessage)
        );
    }

    const QJsonObject data = root.value(QLatin1String("data")).toObject();
    const QJsonValue moviesVal = data.value(QLatin1String("movies"));
    if (!moviesVal.isArray()) {
        // YTS omits "movies" when movie_count == 0.
        return QList<TorrentResult>{};
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://yts.mx"));
    const QJsonArray movies = moviesVal.toArray();
    QList<TorrentResult> results;

    for (const QJsonValue& movieVal : movies) {
        if (!movieVal.isObject()) {
            continue;
        }
        const QJsonObject movie = movieVal.toObject();
        const qint64 movieId = movie.value(QLatin1String("id")).toInteger(0);

        QString titleLong = movie.value(QLatin1String("title_long")).toString().trimmed();
        if (titleLong.isEmpty()) {
            titleLong = movie.value(QLatin1String("title")).toString().trimmed();
            const int year = movie.value(QLatin1String("year")).toInt(0);
            if (!titleLong.isEmpty() && year > 0) {
                titleLong += QStringLiteral(" (%1)").arg(year);
            }
        }
        if (titleLong.isEmpty()) {
            continue;
        }

        const QString imdbCode = movie.value(QLatin1String("imdb_code")).toString().trimmed().toLower();
        double movieRating = -1.0;
        const QJsonValue ratingVal = movie.value(QLatin1String("rating"));
        if (ratingVal.isDouble()) {
            const double parsedRating = ratingVal.toDouble(-1.0);
            if (parsedRating >= 0.0 && parsedRating <= 10.0) {
                movieRating = parsedRating;
            }
        }

        QString posterUrl = movie.value(QLatin1String("medium_cover_image")).toString().trimmed();
        if (posterUrl.isEmpty()) {
            posterUrl = movie.value(QLatin1String("large_cover_image")).toString().trimmed();
        }
        if (posterUrl.isEmpty()) {
            posterUrl = movie.value(QLatin1String("small_cover_image")).toString().trimmed();
        }

        QString overview = movie.value(QLatin1String("summary")).toString().trimmed();
        if (overview.isEmpty()) {
            overview = movie.value(QLatin1String("description_full")).toString().trimmed();
        }
        if (overview.isEmpty()) {
            overview = movie.value(QLatin1String("synopsis")).toString().trimmed();
        }

        QString detailUrl = movie.value(QLatin1String("url")).toString().trimmed();
        if (detailUrl.isEmpty()) {
            const QString slug = movie.value(QLatin1String("slug")).toString().trimmed();
            if (!slug.isEmpty()) {
                detailUrl = base + QStringLiteral("/movies/") + slug;
            }
        }

        const QJsonArray torrents = movie.value(QLatin1String("torrents")).toArray();
        for (const QJsonValue& torrentVal : torrents) {
            if (!torrentVal.isObject()) {
                continue;
            }
            const QJsonObject torrent = torrentVal.toObject();

            const QString quality = torrent.value(QLatin1String("quality")).toString().trimmed();
            const QString type = formatYtsTypeLabel(torrent.value(QLatin1String("type")).toString());
            const QString videoCodec = torrent.value(QLatin1String("video_codec")).toString().trimmed();
            const QString audioChannels = torrent.value(QLatin1String("audio_channels")).toString().trimmed();

            QStringList specParts;
            if (!quality.isEmpty()) {
                specParts.append(quality);
            }
            if (!type.isEmpty()) {
                specParts.append(type);
            }
            if (!videoCodec.isEmpty()) {
                specParts.append(videoCodec);
            }
            if (!audioChannels.isEmpty()) {
                specParts.append(audioChannels);
            }

            const QString fullTitle = specParts.isEmpty()
                ? titleLong
                : QStringLiteral("%1 [%2]").arg(titleLong, specParts.join(QLatin1Char(' ')));

            const QString hash = torrent.value(QLatin1String("hash")).toString().trimmed().toLower();
            const QString torrentUrl = torrent.value(QLatin1String("url")).toString().trimmed();

            qint64 sizeBytes = torrent.value(QLatin1String("size_bytes")).toInteger(-1);
            if (sizeBytes < 0) {
                sizeBytes = ReleaseMetadataParser::parseSizeToBytes(
                    torrent.value(QLatin1String("size")).toString()
                );
            }

            QDateTime uploadTime;
            const qint64 uploadedUnix = torrent.value(QLatin1String("date_uploaded_unix")).toInteger(0);
            if (uploadedUnix > 0) {
                uploadTime = QDateTime::fromSecsSinceEpoch(uploadedUnix, QTimeZone::utc());
            } else {
                const QString uploadedStr = torrent.value(QLatin1String("date_uploaded")).toString().trimmed();
                if (!uploadedStr.isEmpty()) {
                    const QDateTime parsedDt = QDateTime::fromString(
                        uploadedStr,
                        QStringLiteral("yyyy-MM-dd HH:mm:ss")
                    );
                    if (parsedDt.isValid()) {
                        uploadTime = QDateTime(parsedDt.date(), parsedDt.time(), QTimeZone::utc());
                    }
                }
            }

            TorrentResult item;
            item.id = QStringLiteral("yts:%1:%2")
                .arg(movieId)
                .arg(!hash.isEmpty() ? hash : quality);
            item.providerId = QStringLiteral("yts");
            item.providerName = QStringLiteral("YTS");
            item.title = fullTitle;
            item.detailUrl = detailUrl;
            item.infoHash = hash;
            item.magnetUri = buildMagnetUri(hash, fullTitle);
            item.torrentDownloadUrl = torrentUrl;
            item.category = Category::MoviesTV;
            item.sizeBytes = sizeBytes;
            item.seeders = torrent.value(QLatin1String("seeds")).toInt(-1);
            item.leechers = torrent.value(QLatin1String("peers")).toInt(-1);
            item.uploadTime = uploadTime;
            item.imdbId = imdbCode;
            item.rating = movieRating;
            item.posterUrl = posterUrl;
            item.overview = overview;

            ReleaseMetadataParser::enrich(item);

            // Guarantee YTS-supplied rating and IMDb ID are preserved after enrichment.
            if (!imdbCode.isEmpty()) {
                item.imdbId = imdbCode;
            }
            if (movieRating >= 0.0) {
                item.rating = movieRating;
            }

            results.append(std::move(item));
        }
    }

    return results;
}

void YtsProvider::search(
    const SearchQuery& query,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    SearchCallback callback
) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::MoviesTV) {
        callback(QList<TorrentResult>{});
        return;
    }

    const bool hasImdb = query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty();
    if (!hasImdb && query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;

    http.get(
        url,
        options,
        context,
        [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("YTS API request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("YTS HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)
                ));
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
        }
    );
}

void YtsProvider::resolveDetails(
    const TorrentResult& item,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    DetailCallback callback
) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);

    if (!callback) {
        return;
    }

    TorrentResult updated = item;
    if (updated.magnetUri.isEmpty() && !updated.infoHash.isEmpty()) {
        updated.magnetUri = buildMagnetUri(updated.infoHash, updated.title);
    }
    callback(std::move(updated));
}

} // namespace btsearcher

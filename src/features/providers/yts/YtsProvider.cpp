// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/yts/YtsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QStringList>
#include <QTimeZone>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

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
    return QStringLiteral("https://movies-api.accel.li");
}

QList<Category> YtsProvider::supportedCategories() const {
    return {Category::MoviesTV};
}

bool YtsProvider::supportsImdbDirect() const {
    return true;
}

QUrl YtsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://movies-api.accel.li"));
    QString term;
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        term = query.metadata->imdbId.trimmed();
    } else {
        term = query.queryText().trimmed();
    }

    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 50;

    QUrl url(base + QStringLiteral("/api/v2/list_movies.json"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("query_term"), term);
    urlQuery.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    urlQuery.addQueryItem(QStringLiteral("sort_by"), QStringLiteral("seeds"));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> YtsProvider::parseSearchJson(const QByteArray& rawJson,
                                                                          const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty response from YTS API"));
    }

    const json root = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (root.is_discarded()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse YTS JSON"));
    }
    if (!root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected JSON payload from YTS API"));
    }

    const QString status = jsonString(root, "status").trimmed().toLower();
    if (!status.isEmpty() && status != QLatin1String("ok")) {
        const QString statusMessage = jsonString(root, "status_message").trimmed();
        return std::unexpected(
            statusMessage.isEmpty()
                ? QCoreApplication::translate("btsearcher::Providers", "YTS API returned status: %1").arg(status)
                : QCoreApplication::translate("btsearcher::Providers", "YTS API error: %1").arg(statusMessage));
    }

    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_object()) {
        return QList<TorrentResult>{};
    }
    const auto moviesIt = dataIt->find("movies");
    if (moviesIt == dataIt->end() || !moviesIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://movies-api.accel.li"));
    QList<TorrentResult> results;

    for (const json& movie : *moviesIt) {
        if (!movie.is_object()) {
            continue;
        }
        const qint64 movieId = jsonInt64(movie, "id", 0);

        QString titleLong = jsonString(movie, "title_long").trimmed();
        if (titleLong.isEmpty()) {
            titleLong = jsonString(movie, "title").trimmed();
            const int year = jsonInt(movie, "year", 0);
            if (!titleLong.isEmpty() && year > 0) {
                titleLong += QStringLiteral(" (%1)").arg(year);
            }
        }
        if (titleLong.isEmpty()) {
            continue;
        }

        const QString imdbCode = jsonString(movie, "imdb_code").trimmed().toLower();
        double movieRating = -1.0;
        const double parsedRating = jsonDouble(movie, "rating", -1.0);
        if (parsedRating >= 0.0 && parsedRating <= 10.0) {
            movieRating = parsedRating;
        }

        QString posterUrl = jsonString(movie, "medium_cover_image").trimmed();
        if (posterUrl.isEmpty()) {
            posterUrl = jsonString(movie, "large_cover_image").trimmed();
        }
        if (posterUrl.isEmpty()) {
            posterUrl = jsonString(movie, "small_cover_image").trimmed();
        }

        QString overview = jsonString(movie, "summary").trimmed();
        if (overview.isEmpty()) {
            overview = jsonString(movie, "description_full").trimmed();
        }
        if (overview.isEmpty()) {
            overview = jsonString(movie, "synopsis").trimmed();
        }

        QString detailUrl = jsonString(movie, "url").trimmed();
        if (detailUrl.isEmpty()) {
            const QString slug = jsonString(movie, "slug").trimmed();
            if (!slug.isEmpty()) {
                detailUrl = base + QStringLiteral("/movies/") + slug;
            }
        }

        const auto torrentsIt = movie.find("torrents");
        if (torrentsIt == movie.end() || !torrentsIt->is_array()) {
            continue;
        }

        for (const json& torrent : *torrentsIt) {
            if (!torrent.is_object()) {
                continue;
            }

            const QString quality = jsonString(torrent, "quality").trimmed();
            const QString type = formatYtsTypeLabel(jsonString(torrent, "type"));
            const QString videoCodec = jsonString(torrent, "video_codec").trimmed();
            const QString audioChannels = jsonString(torrent, "audio_channels").trimmed();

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

            const QString hash = jsonString(torrent, "hash").trimmed().toLower();
            const QString torrentUrl = jsonString(torrent, "url").trimmed();

            qint64 sizeBytes = jsonInt64(torrent, "size_bytes", -1);
            if (sizeBytes < 0) {
                sizeBytes = ReleaseMetadataParser::parseSizeToBytes(jsonString(torrent, "size"));
            }

            QDateTime uploadTime;
            const qint64 uploadedUnix = jsonInt64(torrent, "date_uploaded_unix", 0);
            if (uploadedUnix > 0) {
                uploadTime = QDateTime::fromSecsSinceEpoch(uploadedUnix, QTimeZone(0));
            } else {
                const QString uploadedStr = jsonString(torrent, "date_uploaded").trimmed();
                if (!uploadedStr.isEmpty()) {
                    const QDateTime parsedDt =
                        QDateTime::fromString(uploadedStr, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
                    if (parsedDt.isValid()) {
                        uploadTime = QDateTime(parsedDt.date(), parsedDt.time(), QTimeZone(0));
                    }
                }
            }

            TorrentResult item;
            item.id = QStringLiteral("yts:%1:%2").arg(movieId).arg(!hash.isEmpty() ? hash : quality);
            item.providerId = QStringLiteral("yts");
            item.providerName = QStringLiteral("YTS");
            item.title = fullTitle;
            item.detailUrl = detailUrl;
            item.infoHash = hash;
            item.magnetUri = buildMagnetUri(hash, fullTitle);
            item.torrentDownloadUrl = torrentUrl;
            item.category = Category::MoviesTV;
            item.sizeBytes = sizeBytes;
            item.seeders = jsonInt(torrent, "seeds", -1);
            item.leechers = jsonInt(torrent, "peers", -1);
            item.uploadTime = uploadTime;
            item.imdbId = imdbCode;
            item.rating = movieRating;
            item.posterUrl = posterUrl;
            item.overview = overview;

            ReleaseMetadataParser::enrich(item);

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

void YtsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                         SearchCallback callback) {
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

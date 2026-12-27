// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/TorrentsCsvProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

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

QString jsonToString(const QJsonValue& value) {
    if (value.isString()) {
        return value.toString().trimmed();
    }
    if (value.isDouble()) {
        return QString::number(value.toInteger());
    }
    return {};
}

qint64 jsonToInt64(const QJsonValue& value, qint64 fallback = -1) {
    if (value.isDouble()) {
        return value.toInteger(fallback);
    }
    if (value.isString()) {
        bool ok = false;
        const qint64 parsed = value.toString().trimmed().toLongLong(&ok);
        return ok ? parsed : fallback;
    }
    return fallback;
}

int jsonToInt(const QJsonValue& value, int fallback = -1) {
    const qint64 parsed = jsonToInt64(value, fallback);
    return parsed < 0 ? fallback : static_cast<int>(parsed);
}

Category inferCategoryFromTitle(const QString& title) {
    static const QRegularExpression kBooksRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(epub|pdf|azw3|mobi|djvu|fb2|cbz|cbr|audiobook|m4b|ebook)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAnimeRe(
        QStringLiteral(
            R"((?:^\[(?:subsplease|erai-raws|horriblesubs|judas|ember)\]|(?<![A-Za-z0-9])anime(?![A-Za-z0-9])))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kGamesRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])(fitgirl|dodi|repack|codex|rune|tenoke|elamigos|gog|skidrow|plaza|nsp|xci|ps4|ps5)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kMusicRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(flac|mp3|320kbps|discography|ost|soundtrack|alac|vinyl)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kMoviesTvRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])(2160p|1080p|720p|480p|bluray|bdrip|web-dl|webrip|hdtv|remux|s\d{2}e\d{2})(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSoftwareRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])(windows|macos|linux|ubuntu|debian|android|apk|portable|x64|amd64|iso|keygen|patch)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);

    if (kBooksRe.match(title).hasMatch()) {
        return Category::Books;
    }
    if (kAnimeRe.match(title).hasMatch()) {
        return Category::Anime;
    }
    if (kGamesRe.match(title).hasMatch()) {
        return Category::Games;
    }
    if (kMoviesTvRe.match(title).hasMatch()) {
        return Category::MoviesTV;
    }
    if (kMusicRe.match(title).hasMatch()) {
        return Category::Music;
    }
    if (kSoftwareRe.match(title).hasMatch()) {
        return Category::Software;
    }
    return Category::Other;
}

QString sanitizeTsQuery(const QString& raw) {
    static const QRegularExpression kTsQueryMetaRe(QStringLiteral(R"([:&|!()'"<>*\\/;?=]+)"));
    QString cleaned = raw;
    cleaned.replace(kTsQueryMetaRe, QStringLiteral(" "));
    return cleaned.simplified();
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
        Category::All,   Category::MoviesTV, Category::Books, Category::Games,
        Category::Music, Category::Software, Category::Anime,
    };
}

bool TorrentsCsvProvider::requiresAuth() const {
    return false;
}

QUrl TorrentsCsvProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString sanitized = sanitizeTsQuery(query.queryText());
    if (sanitized.isEmpty()) {
        return {};
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://torrents-csv.com"));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;

    QUrl url(base + QStringLiteral("/service/search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), sanitized);
    urlQuery.addQueryItem(QStringLiteral("size"), QString::number(limit));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> TorrentsCsvProvider::parseSearchJson(const QByteArray& json,
                                                                                  const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from Torrents-CSV"));
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse Torrents-CSV JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from Torrents-CSV"));
    }

    const QJsonValue torrentsVal = doc.object().value(QLatin1String("torrents"));
    if (!torrentsVal.isArray()) {
        return QList<TorrentResult>{};
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://torrents-csv.com"));
    const QJsonArray torrents = torrentsVal.toArray();
    QList<TorrentResult> results;
    results.reserve(torrents.size());

    for (const auto& entryVal : torrents) {
        if (!entryVal.isObject()) {
            continue;
        }
        const QJsonObject obj = entryVal.toObject();

        const QString infoHash = jsonToString(obj.value(QLatin1String("infohash"))).toLower();
        const QString name = jsonToString(obj.value(QLatin1String("name")));
        const QString rawId = jsonToString(obj.value(QLatin1String("id")));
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
        item.sizeBytes = jsonToInt64(obj.value(QLatin1String("size_bytes")), -1);
        item.seeders = jsonToInt(obj.value(QLatin1String("seeders")), -1);
        item.leechers = jsonToInt(obj.value(QLatin1String("leechers")), -1);

        const qint64 createdUnix = jsonToInt64(obj.value(QLatin1String("created_unix")), 0);
        if (createdUnix > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(createdUnix, QTimeZone::utc());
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

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const RequestOptions options = buildRequestOptions(config);
    const Category requestedCategory = query.category;
    const int maxResults = query.maxResultsPerProvider;

    http.get(url, options, context,
             [base, requestedCategory, maxResults,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (resp.isCloudflareOrBlocked) {
                     cb(std::unexpected(QStringLiteral("Torrents-CSV request was blocked by anti-bot protection.")));
                     return;
                 }
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(
                         QStringLiteral("Torrents-CSV HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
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

void TorrentsCsvProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                         QObject* context, DetailCallback callback) {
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

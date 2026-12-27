// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataResolver.h"

#include "shared/logging/Logger.h"

#include <QPointer>
#include <QUrl>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <utility>

namespace btsearcher {
namespace {

constexpr int kTmdbBearerKeyThreshold = 40;

MetadataInfo makeMinimalImdbInfo(const QString& imdbId) {
    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.idValue = imdbId.toLower();
    info.imdbId = imdbId.toLower();
    return info;
}

} // namespace

MetadataResolver::MetadataResolver(HttpClient& http, AppDatabase& db)
    : m_http(http), m_cache(db), m_alive(std::make_shared<bool>(true)) {}

MetadataResolver::~MetadataResolver() {
    *m_alive = false;
}

QString MetadataResolver::makeCacheKey(const ParsedMetadataId& id) {
    return MetadataCache::makeCacheKey(id);
}

std::optional<MetadataInfo> MetadataResolver::loadFromCache(const QString& key) const {
    return m_cache.load(key);
}

bool MetadataResolver::saveToCache(const QString& key, const MetadataInfo& info) {
    return m_cache.save(key, info, kCacheTtlDays);
}

bool MetadataResolver::clearCache() {
    return m_cache.clear();
}

RequestOptions MetadataResolver::buildTmdbRequestOptions(const QString& apiKey) {
    RequestOptions opts;
    opts.headers.insert("Accept", "application/json");
    const QString trimmed = apiKey.trimmed();
    if (trimmed.size() > kTmdbBearerKeyThreshold) {
        opts.headers.insert("Authorization", "Bearer " + trimmed.toUtf8());
    }
    return opts;
}

QUrl MetadataResolver::buildTmdbUrl(const QString& path, const QUrlQuery& extraQuery, const QString& apiKey) {
    QUrl url(QStringLiteral("https://api.themoviedb.org") + path);
    QUrlQuery query = extraQuery;
    const QString trimmed = apiKey.trimmed();
    if (!trimmed.isEmpty() && trimmed.size() <= kTmdbBearerKeyThreshold) {
        query.addQueryItem(QStringLiteral("api_key"), trimmed);
    }
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    return url;
}

void MetadataResolver::resolve(const ParsedMetadataId& id, const QString& tmdbApiKey, const QString& omdbApiKey,
                               QObject* context, ResolveCallback callback) {
    if (!callback) {
        return;
    }
    if (!id.isValid()) {
        callback(std::unexpected(QStringLiteral("Invalid metadata ID")));
        return;
    }

    const QString cacheKey = makeCacheKey(id);
    if (auto cached = loadFromCache(cacheKey); cached.has_value()) {
        Logger::debug(QStringLiteral("MetadataResolver"), QStringLiteral("Cache hit for %1").arg(cacheKey));
        callback(std::move(*cached));
        return;
    }

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    auto makeHandler = [this, alive, hasContext, contextGuard,
                        cacheKey](QString sourceName, ResolveCallback cb,
                                  std::function<std::expected<MetadataInfo, QString>(const QByteArray&)> parser) {
        return [this, alive, hasContext, contextGuard, cacheKey, sourceName = std::move(sourceName), cb = std::move(cb),
                parser = std::move(parser)](std::expected<HttpResponse, QString> response) mutable {
            if (!*alive || (hasContext && contextGuard.isNull())) {
                return;
            }
            if (!response) {
                Logger::warn(QStringLiteral("MetadataResolver"),
                             QStringLiteral("%1 request error: %2").arg(sourceName, response.error()));
                cb(std::unexpected(response.error()));
                return;
            }
            if (!response->isSuccess()) {
                const QString err =
                    QStringLiteral("%1 request failed (HTTP %2)").arg(sourceName).arg(response->statusCode);
                Logger::warn(QStringLiteral("MetadataResolver"), err);
                cb(std::unexpected(err));
                return;
            }
            auto parsed = parser(response->body);
            if (parsed) {
                saveToCache(cacheKey, *parsed);
            }
            cb(std::move(parsed));
        };
    };

    switch (id.type) {
    case MetadataIdType::Imdb:
        resolveImdbChain(cacheKey, id.normalizedId.toLower(), tmdbApiKey.trimmed(), omdbApiKey.trimmed(), context,
                         std::move(callback));
        return;

    case MetadataIdType::TmdbMovie: {
        const QString key = tmdbApiKey.trimmed();
        if (key.isEmpty()) {
            callback(std::unexpected(QStringLiteral("TMDb API key is required to resolve TMDb movie IDs")));
            return;
        }
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("append_to_response"), QStringLiteral("external_ids"));
        const QUrl url = buildTmdbUrl(QStringLiteral("/3/movie/%1").arg(id.normalizedId), query, key);
        m_http.get(url, buildTmdbRequestOptions(key), context,
                   makeHandler(QStringLiteral("TMDb movie"), std::move(callback),
                               [tmdbId = id.normalizedId](const QByteArray& body) {
                                   return parseTmdbMovieJson(body, tmdbId);
                               }));
        return;
    }

    case MetadataIdType::TmdbTv: {
        const QString key = tmdbApiKey.trimmed();
        if (key.isEmpty()) {
            callback(std::unexpected(QStringLiteral("TMDb API key is required to resolve TMDb TV IDs")));
            return;
        }
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("append_to_response"), QStringLiteral("external_ids"));
        const QUrl url = buildTmdbUrl(QStringLiteral("/3/tv/%1").arg(id.normalizedId), query, key);
        m_http.get(
            url, buildTmdbRequestOptions(key), context,
            makeHandler(QStringLiteral("TMDb TV"), std::move(callback),
                        [tmdbId = id.normalizedId](const QByteArray& body) { return parseTmdbTvJson(body, tmdbId); }));
        return;
    }

    case MetadataIdType::Isbn: {
        QUrl url(QStringLiteral("https://openlibrary.org/api/books"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("bibkeys"), QStringLiteral("ISBN:") + id.normalizedId);
        query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        query.addQueryItem(QStringLiteral("jscmd"), QStringLiteral("data"));
        url.setQuery(query);

        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.get(
            url, opts, context,
            makeHandler(QStringLiteral("OpenLibrary"), std::move(callback),
                        [isbn = id.normalizedId](const QByteArray& body) { return parseOpenLibraryJson(body, isbn); }));
        return;
    }

    case MetadataIdType::SteamAppId: {
        QUrl url(QStringLiteral("https://store.steampowered.com/api/appdetails"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("appids"), id.normalizedId);
        url.setQuery(query);

        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Steam Store"), std::move(callback),
                               [appId = id.normalizedId](const QByteArray& body) {
                                   return parseSteamAppDetailsJson(body, appId);
                               }));
        return;
    }

    case MetadataIdType::Bangumi: {
        const QUrl url(QStringLiteral("https://api.bgm.tv/v0/subjects/%1").arg(id.normalizedId));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");
        opts.headers.insert("User-Agent", "BTSearcher/1.0 (https://github.com/btsearcher)");

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Bangumi"), std::move(callback),
                               [subjectId = id.normalizedId](const QByteArray& body) {
                                   return parseBangumiSubjectJson(body, subjectId);
                               }));
        return;
    }

    case MetadataIdType::AniList: {
        bool ok = false;
        const int mediaId = id.normalizedId.toInt(&ok);
        if (!ok || mediaId <= 0) {
            callback(std::unexpected(QStringLiteral("Invalid AniList numeric ID")));
            return;
        }
        const nlohmann::json payload = {
            {"query", "query($id:Int){Media(id:$id){id title{romaji english native} synonyms "
                      "startDate{year} seasonYear averageScore description(asHtml:false) genres "
                      "coverImage{large medium}}}"},
            {"variables", {{"id", mediaId}}},
        };
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.postJson(QUrl(QStringLiteral("https://graphql.anilist.co")), QByteArray::fromStdString(payload.dump()),
                        opts, context,
                        makeHandler(QStringLiteral("AniList"), std::move(callback),
                                    [anilistId = id.normalizedId](const QByteArray& body) {
                                        return parseAniListGraphQlJson(body, anilistId);
                                    }));
        return;
    }

    case MetadataIdType::Vndb: {
        const nlohmann::json payload = {
            {"filters", {"id", "=", id.normalizedId.toLower().toStdString()}},
            {"fields", "id,title,alttitle,titles{title,latin},released,rating,description,image.url"},
        };
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.postJson(
            QUrl(QStringLiteral("https://api.vndb.org/kana/vn")), QByteArray::fromStdString(payload.dump()), opts,
            context,
            makeHandler(QStringLiteral("VNDB"), std::move(callback),
                        [vndbId = id.normalizedId](const QByteArray& body) { return parseVndbJson(body, vndbId); }));
        return;
    }

    case MetadataIdType::None:
        break;
    }

    callback(std::unexpected(QStringLiteral("Unsupported metadata ID type")));
}

void MetadataResolver::resolveImdbChain(const QString& cacheKey, const QString& imdbId, const QString& tmdbApiKey,
                                        const QString& omdbApiKey, QObject* context, ResolveCallback callback) {
    if (tmdbApiKey.isEmpty()) {
        resolveImdbViaOmdbOrSuggestion(cacheKey, imdbId, omdbApiKey, context, std::move(callback));
        return;
    }

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("external_source"), QStringLiteral("imdb_id"));
    const QUrl url = buildTmdbUrl(QStringLiteral("/3/find/%1").arg(imdbId), query, tmdbApiKey);

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    m_http.get(url, buildTmdbRequestOptions(tmdbApiKey), context,
               [this, alive, hasContext, contextGuard, cacheKey, imdbId, omdbApiKey,
                cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                   if (!*alive || (hasContext && contextGuard.isNull())) {
                       return;
                   }
                   if (response && response->isSuccess()) {
                       if (auto parsed = parseTmdbFindJson(response->body, imdbId); parsed.has_value()) {
                           saveToCache(cacheKey, *parsed);
                           cb(std::move(parsed));
                           return;
                       }
                   }
                   resolveImdbViaOmdbOrSuggestion(cacheKey, imdbId, omdbApiKey, contextGuard.data(), std::move(cb));
               });
}

void MetadataResolver::resolveImdbViaOmdbOrSuggestion(const QString& cacheKey, const QString& imdbId,
                                                      const QString& omdbApiKey, QObject* context,
                                                      ResolveCallback callback) {
    if (omdbApiKey.isEmpty()) {
        resolveImdbViaSuggestion(cacheKey, imdbId, context, std::move(callback));
        return;
    }

    QUrl url(QStringLiteral("https://www.omdbapi.com/"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("i"), imdbId);
    query.addQueryItem(QStringLiteral("apikey"), omdbApiKey);
    url.setQuery(query);

    RequestOptions opts;
    opts.headers.insert("Accept", "application/json");

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    m_http.get(url, opts, context,
               [this, alive, hasContext, contextGuard, cacheKey, imdbId,
                cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                   if (!*alive || (hasContext && contextGuard.isNull())) {
                       return;
                   }
                   if (response && response->isSuccess()) {
                       if (auto parsed = parseOmdbJson(response->body, imdbId); parsed.has_value()) {
                           saveToCache(cacheKey, *parsed);
                           cb(std::move(parsed));
                           return;
                       }
                   }
                   resolveImdbViaSuggestion(cacheKey, imdbId, contextGuard.data(), std::move(cb));
               });
}

void MetadataResolver::resolveImdbViaSuggestion(const QString& cacheKey, const QString& imdbId, QObject* context,
                                                ResolveCallback callback) {
    const QUrl url(QStringLiteral("https://v3.sg.media-imdb.com/suggestion/t/%1.json").arg(imdbId));
    RequestOptions opts;
    opts.headers.insert("Accept", "application/json");

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    m_http.get(url, opts, context,
               [this, alive, hasContext, contextGuard, cacheKey, imdbId,
                cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                   if (!*alive || (hasContext && contextGuard.isNull())) {
                       return;
                   }
                   if (response && response->isSuccess()) {
                       if (auto parsed = parseImdbSuggestionJson(response->body, imdbId); parsed.has_value()) {
                           saveToCache(cacheKey, *parsed);
                           cb(std::move(parsed));
                           return;
                       }
                   }
                   cb(makeMinimalImdbInfo(imdbId));
               });
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbMovieJson(const QByteArray& json,
                                                                          const QString& fallbackTmdbId) {
    return MetadataJsonParsers::parseTmdbMovieJson(json, fallbackTmdbId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbTvJson(const QByteArray& json,
                                                                       const QString& fallbackTmdbId) {
    return MetadataJsonParsers::parseTmdbTvJson(json, fallbackTmdbId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbFindJson(const QByteArray& json,
                                                                         const QString& imdbId) {
    return MetadataJsonParsers::parseTmdbFindJson(json, imdbId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseOmdbJson(const QByteArray& json,
                                                                     const QString& fallbackImdbId) {
    return MetadataJsonParsers::parseOmdbJson(json, fallbackImdbId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseImdbSuggestionJson(const QByteArray& json,
                                                                               const QString& imdbId) {
    return MetadataJsonParsers::parseImdbSuggestionJson(json, imdbId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseOpenLibraryJson(const QByteArray& json,
                                                                            const QString& isbn) {
    return MetadataJsonParsers::parseOpenLibraryJson(json, isbn);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseSteamAppDetailsJson(const QByteArray& json,
                                                                                const QString& appId) {
    return MetadataJsonParsers::parseSteamAppDetailsJson(json, appId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseBangumiSubjectJson(const QByteArray& json,
                                                                               const QString& fallbackId) {
    return MetadataJsonParsers::parseBangumiSubjectJson(json, fallbackId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseAniListGraphQlJson(const QByteArray& json,
                                                                               const QString& fallbackId) {
    return MetadataJsonParsers::parseAniListGraphQlJson(json, fallbackId);
}

std::expected<MetadataInfo, QString> MetadataResolver::parseVndbJson(const QByteArray& json,
                                                                     const QString& fallbackId) {
    return MetadataJsonParsers::parseVndbJson(json, fallbackId);
}

} // namespace btsearcher

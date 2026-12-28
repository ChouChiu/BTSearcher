// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataResolver.h"

#include "shared/logging/Logger.h"

#include <QCoreApplication>
#include <QPointer>
#include <QUrl>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

constexpr int kTmdbBearerKeyThreshold = 40;
constexpr const char* kMetadataUserAgent = "BTSearcher/1.0 (https://github.com/btsearcher)";

bool isDigitsOnly(const QString& value) {
    return !value.isEmpty() && std::ranges::all_of(value, [](const QChar ch) { return ch.isDigit(); });
}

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

QUrl MetadataResolver::buildWikidataSparqlUrl(const ParsedMetadataId& id) {
    const QString safeId = id.normalizedId.trimmed();
    if (!isDigitsOnly(safeId)) {
        return {};
    }

    QString matchClause;
    if (id.type == MetadataIdType::Douban) {
        if (id.mediaKindHint == MetadataMediaKind::Book) {
            matchClause = QStringLiteral("{ ?item wdt:P6442 \"%1\". } UNION { ?item wdt:P10319 \"%1\". }").arg(safeId);
        } else if (id.mediaKindHint == MetadataMediaKind::Music) {
            matchClause = QStringLiteral("?item wdt:P6445 \"%1\".").arg(safeId);
        } else if (id.mediaKindHint == MetadataMediaKind::Movie || id.mediaKindHint == MetadataMediaKind::TvSeries) {
            matchClause = QStringLiteral("?item wdt:P4529 \"%1\".").arg(safeId);
        } else {
            matchClause =
                QStringLiteral(
                    "{ ?item wdt:P4529 \"%1\". } UNION { ?item wdt:P6442 \"%1\". } UNION { ?item wdt:P10319 \"%1\". }")
                    .arg(safeId);
        }
    } else if (id.type == MetadataIdType::TmdbMovie) {
        matchClause = QStringLiteral("?item wdt:P4947 \"%1\".").arg(safeId);
    } else if (id.type == MetadataIdType::TmdbTv) {
        matchClause = QStringLiteral("?item wdt:P4983 \"%1\".").arg(safeId);
    } else {
        return {};
    }

    const QString sparql =
        QStringLiteral("SELECT ?item "
                       "(SAMPLE(?imdb) AS ?imdbId) "
                       "(SAMPLE(?tmdbMovie) AS ?tmdbMovieId) "
                       "(SAMPLE(?tmdbTv) AS ?tmdbTvId) "
                       "(SAMPLE(?doubanFilm) AS ?doubanFilmId) "
                       "(SAMPLE(?doubanBook) AS ?doubanBookId) "
                       "(SAMPLE(?isbn13) AS ?isbn13Val) "
                       "(SAMPLE(?origTitle) AS ?origTitleVal) "
                       "(SAMPLE(?pubDate) AS ?pubDateVal) "
                       "(SAMPLE(?startDate) AS ?startDateVal) "
                       "(SAMPLE(?labelZhCn) AS ?zhCnLabel) "
                       "(SAMPLE(?labelZhHans) AS ?zhHansLabel) "
                       "(SAMPLE(?labelZh) AS ?zhLabel) "
                       "(SAMPLE(?labelEn) AS ?enLabel) "
                       "(SAMPLE(?labelMul) AS ?mulLabel) "
                       "(SAMPLE(?descZh) AS ?zhDesc) "
                       "(SAMPLE(?descEn) AS ?enDesc) "
                       "(GROUP_CONCAT(DISTINCT ?alias; SEPARATOR=\"|\") AS ?aliases) "
                       "WHERE { "
                       "%1 "
                       "OPTIONAL { ?item wdt:P345 ?imdb. } "
                       "OPTIONAL { ?item wdt:P4947 ?tmdbMovie. } "
                       "OPTIONAL { ?item wdt:P4983 ?tmdbTv. } "
                       "OPTIONAL { ?item wdt:P4529 ?doubanFilm. } "
                       "OPTIONAL { ?item wdt:P6442 ?doubanBook. } "
                       "OPTIONAL { ?item wdt:P212 ?isbn13. } "
                       "OPTIONAL { ?item wdt:P1476 ?origTitle. } "
                       "OPTIONAL { ?item wdt:P577 ?pubDate. } "
                       "OPTIONAL { ?item wdt:P580 ?startDate. } "
                       "OPTIONAL { ?item rdfs:label ?labelZhCn FILTER(LANG(?labelZhCn) = \"zh-cn\") } "
                       "OPTIONAL { ?item rdfs:label ?labelZhHans FILTER(LANG(?labelZhHans) = \"zh-hans\") } "
                       "OPTIONAL { ?item rdfs:label ?labelZh FILTER(LANG(?labelZh) = \"zh\") } "
                       "OPTIONAL { ?item rdfs:label ?labelEn FILTER(LANG(?labelEn) = \"en\") } "
                       "OPTIONAL { ?item rdfs:label ?labelMul FILTER(LANG(?labelMul) = \"mul\") } "
                       "OPTIONAL { ?item schema:description ?descZh FILTER(LANG(?descZh) = \"zh\") } "
                       "OPTIONAL { ?item schema:description ?descEn FILTER(LANG(?descEn) = \"en\") } "
                       "OPTIONAL { ?item skos:altLabel ?alias FILTER(LANG(?alias) IN "
                       "(\"zh\",\"zh-hans\",\"zh-cn\",\"en\",\"mul\")) } "
                       "} GROUP BY ?item LIMIT 1")
            .arg(matchClause);

    QUrl url(QStringLiteral("https://query.wikidata.org/sparql"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    query.addQueryItem(QStringLiteral("query"), sparql);
    url.setQuery(query);
    return url;
}

void MetadataResolver::resolve(const ParsedMetadataId& id, const QString& tmdbApiKey, const QString& omdbApiKey,
                               QObject* context, ResolveCallback callback) {
    if (!callback) {
        return;
    }
    if (!id.isValid()) {
        callback(std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver", "Invalid metadata ID.")));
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
                cb(std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver", "%1 request failed: %2")
                                       .arg(sourceName, response.error())));
                return;
            }
            if (!response->isSuccess()) {
                const QString err =
                    QCoreApplication::translate("btsearcher::MetadataResolver", "%1 request failed (HTTP %2).")
                        .arg(sourceName)
                        .arg(response->statusCode);
                Logger::warn(QStringLiteral("MetadataResolver"),
                             QStringLiteral("%1 request failed (HTTP %2)").arg(sourceName).arg(response->statusCode));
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
            resolveViaWikidata(cacheKey, id, context, std::move(callback));
            return;
        }
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("append_to_response"), QStringLiteral("external_ids"));
        const QUrl url = buildTmdbUrl(QStringLiteral("/3/movie/%1").arg(id.normalizedId), query, key);
        m_http.get(url, buildTmdbRequestOptions(key), context,
                   makeHandler(QStringLiteral("TMDb movie"), std::move(callback),
                               [tmdbId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseTmdbMovieJson(body, tmdbId);
                               }));
        return;
    }

    case MetadataIdType::TmdbTv: {
        const QString key = tmdbApiKey.trimmed();
        if (key.isEmpty()) {
            resolveViaWikidata(cacheKey, id, context, std::move(callback));
            return;
        }
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("append_to_response"), QStringLiteral("external_ids"));
        const QUrl url = buildTmdbUrl(QStringLiteral("/3/tv/%1").arg(id.normalizedId), query, key);
        m_http.get(url, buildTmdbRequestOptions(key), context,
                   makeHandler(QStringLiteral("TMDb TV"), std::move(callback),
                               [tmdbId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseTmdbTvJson(body, tmdbId);
                               }));
        return;
    }

    case MetadataIdType::Douban:
        resolveViaWikidata(cacheKey, id, context, std::move(callback));
        return;

    case MetadataIdType::TvMaze: {
        if (!isDigitsOnly(id.normalizedId)) {
            callback(std::unexpected(
                QCoreApplication::translate("btsearcher::MetadataResolver", "Invalid TVMaze numeric ID.")));
            return;
        }
        const QUrl url(QStringLiteral("https://api.tvmaze.com/shows/%1").arg(id.normalizedId));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("TVMaze"), std::move(callback),
                               [showId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseTvMazeShowJson(body, showId);
                               }));
        return;
    }

    case MetadataIdType::Deezer: {
        QString kind = QStringLiteral("album");
        QString numericId = id.normalizedId.trimmed();
        if (numericId.startsWith(QLatin1String("track:"), Qt::CaseInsensitive)) {
            kind = QStringLiteral("track");
            numericId = numericId.mid(6).trimmed();
        } else if (numericId.startsWith(QLatin1String("album:"), Qt::CaseInsensitive)) {
            kind = QStringLiteral("album");
            numericId = numericId.mid(6).trimmed();
        }
        if (!isDigitsOnly(numericId)) {
            callback(std::unexpected(
                QCoreApplication::translate("btsearcher::MetadataResolver", "Invalid Deezer numeric ID.")));
            return;
        }
        const QUrl url(QStringLiteral("https://api.deezer.com/%1/%2").arg(kind, numericId));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        const bool isTrack = (kind == QLatin1String("track"));
        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Deezer"), std::move(callback),
                               [isTrack, deezerId = id.normalizedId](const QByteArray& body) {
                                   return isTrack ? MetadataJsonParsers::parseDeezerTrackJson(body, deezerId)
                                                  : MetadataJsonParsers::parseDeezerAlbumJson(body, deezerId);
                               }));
        return;
    }

    case MetadataIdType::Itunes: {
        if (!isDigitsOnly(id.normalizedId)) {
            callback(std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                 "Invalid Apple Music / iTunes numeric ID.")));
            return;
        }
        QUrl url(QStringLiteral("https://itunes.apple.com/lookup"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("id"), id.normalizedId);
        query.addQueryItem(QStringLiteral("entity"), QStringLiteral("album"));
        url.setQuery(query);

        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Apple Music"), std::move(callback),
                               [itunesId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseItunesJson(body, MetadataIdType::Itunes, itunesId);
                               }));
        return;
    }

    case MetadataIdType::MusicQuery: {
        const QString term = id.normalizedId.trimmed();
        if (term.isEmpty()) {
            callback(std::unexpected(
                QCoreApplication::translate("btsearcher::MetadataResolver", "Music search query is empty.")));
            return;
        }
        QUrl url(QStringLiteral("https://itunes.apple.com/search"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("term"), term);
        query.addQueryItem(QStringLiteral("entity"), QStringLiteral("album"));
        query.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
        url.setQuery(query);

        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");

        m_http.get(
            url, opts, context,
            makeHandler(QStringLiteral("Apple Music"), std::move(callback), [musicTerm = term](const QByteArray& body) {
                return MetadataJsonParsers::parseItunesJson(body, MetadataIdType::MusicQuery, musicTerm);
            }));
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

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("OpenLibrary"), std::move(callback),
                               [isbn = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseOpenLibraryJson(body, isbn);
                               }));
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
                                   return MetadataJsonParsers::parseSteamAppDetailsJson(body, appId);
                               }));
        return;
    }

    case MetadataIdType::Bangumi: {
        const QUrl url(QStringLiteral("https://api.bgm.tv/v0/subjects/%1").arg(id.normalizedId));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");
        opts.headers.insert("User-Agent", kMetadataUserAgent);

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Bangumi"), std::move(callback),
                               [subjectId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseBangumiSubjectJson(body, subjectId);
                               }));
        return;
    }

    case MetadataIdType::AniList: {
        bool ok = false;
        const int mediaId = id.normalizedId.toInt(&ok);
        if (!ok || mediaId <= 0) {
            callback(std::unexpected(
                QCoreApplication::translate("btsearcher::MetadataResolver", "Invalid AniList numeric ID.")));
            return;
        }
        const nlohmann::json payload = {
            {"query", "query($id:Int){Media(id:$id){id type title{romaji english native} synonyms "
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
                                        return MetadataJsonParsers::parseAniListGraphQlJson(body, anilistId);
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

        m_http.postJson(QUrl(QStringLiteral("https://api.vndb.org/kana/vn")), QByteArray::fromStdString(payload.dump()),
                        opts, context,
                        makeHandler(QStringLiteral("VNDB"), std::move(callback),
                                    [vndbId = id.normalizedId](const QByteArray& body) {
                                        return MetadataJsonParsers::parseVndbJson(body, vndbId);
                                    }));
        return;
    }

    case MetadataIdType::OpenLibrary: {
        const QUrl url(QStringLiteral("https://openlibrary.org/works/%1.json").arg(id.normalizedId.toUpper()));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");
        opts.headers.insert("User-Agent", kMetadataUserAgent);

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("Open Library"), std::move(callback),
                               [workId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseOpenLibraryWorkJson(body, workId);
                               }));
        return;
    }

    case MetadataIdType::MangaDex: {
        const QUrl url(
            QStringLiteral("https://api.mangadex.org/manga/%1?includes[]=cover_art").arg(id.normalizedId.toLower()));
        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");
        opts.headers.insert("User-Agent", kMetadataUserAgent);

        m_http.get(url, opts, context,
                   makeHandler(QStringLiteral("MangaDex"), std::move(callback),
                               [mangaId = id.normalizedId](const QByteArray& body) {
                                   return MetadataJsonParsers::parseMangaDexJson(body, mangaId);
                               }));
        return;
    }

    case MetadataIdType::None:
        break;
    }

    callback(
        std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver", "Unsupported metadata ID type.")));
}

void MetadataResolver::resolveViaWikidata(const QString& cacheKey, const ParsedMetadataId& id, QObject* context,
                                          ResolveCallback callback) {
    const QUrl url = buildWikidataSparqlUrl(id);
    if (!url.isValid()) {
        callback(std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Invalid numeric ID for Wikidata lookup.")));
        return;
    }

    RequestOptions opts;
    opts.headers.insert("Accept", "application/sparql-results+json");
    opts.headers.insert("User-Agent", kMetadataUserAgent);

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    m_http.get(url, opts, context,
               [this, alive, hasContext, contextGuard, cacheKey, id,
                cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                   if (!*alive || (hasContext && contextGuard.isNull())) {
                       return;
                   }
                   if (!response) {
                       Logger::warn(QStringLiteral("MetadataResolver"),
                                    QStringLiteral("Wikidata request error: %1").arg(response.error()));
                       cb(std::unexpected(
                           QCoreApplication::translate("btsearcher::MetadataResolver", "Wikidata request failed: %1")
                               .arg(response.error())));
                       return;
                   }
                   if (!response->isSuccess()) {
                       const QString err = QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                       "Wikidata request failed (HTTP %1).")
                                               .arg(response->statusCode);
                       Logger::warn(QStringLiteral("MetadataResolver"),
                                    QStringLiteral("Wikidata request failed (HTTP %1)").arg(response->statusCode));
                       cb(std::unexpected(err));
                       return;
                   }
                   auto parsed = MetadataJsonParsers::parseWikidataSparqlJson(response->body, id.type, id.normalizedId,
                                                                              id.mediaKindHint);
                   if (parsed) {
                       saveToCache(cacheKey, *parsed);
                   }
                   cb(std::move(parsed));
               });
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
                       if (auto parsed = MetadataJsonParsers::parseTmdbFindJson(response->body, imdbId);
                           parsed.has_value()) {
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
                       if (auto parsed = MetadataJsonParsers::parseOmdbJson(response->body, imdbId);
                           parsed.has_value()) {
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
                       if (auto parsed = MetadataJsonParsers::parseImdbSuggestionJson(response->body, imdbId);
                           parsed.has_value()) {
                           saveToCache(cacheKey, *parsed);
                           cb(std::move(parsed));
                           return;
                       }
                   }
                   cb(makeMinimalImdbInfo(imdbId));
               });
}

} // namespace btsearcher

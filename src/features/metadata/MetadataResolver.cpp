// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataResolver.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPointer>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>

#include <utility>

namespace btsearcher {
namespace {

constexpr const char* kTmdbImageBase = "https://image.tmdb.org/t/p/w500";
constexpr int kTmdbBearerKeyThreshold = 40;

QString idTypeToString(MetadataIdType type) {
    switch (type) {
    case MetadataIdType::Imdb:
        return QStringLiteral("imdb");
    case MetadataIdType::TmdbMovie:
        return QStringLiteral("tmdb_movie");
    case MetadataIdType::TmdbTv:
        return QStringLiteral("tmdb_tv");
    case MetadataIdType::Isbn:
        return QStringLiteral("isbn");
    case MetadataIdType::SteamAppId:
        return QStringLiteral("steam");
    case MetadataIdType::Bangumi:
        return QStringLiteral("bangumi");
    case MetadataIdType::None:
        break;
    }
    return QStringLiteral("none");
}

MetadataIdType idTypeFromString(const QString& value) {
    const QString lower = value.trimmed().toLower();
    if (lower == QLatin1String("imdb")) {
        return MetadataIdType::Imdb;
    }
    if (lower == QLatin1String("tmdb_movie")) {
        return MetadataIdType::TmdbMovie;
    }
    if (lower == QLatin1String("tmdb_tv")) {
        return MetadataIdType::TmdbTv;
    }
    if (lower == QLatin1String("isbn")) {
        return MetadataIdType::Isbn;
    }
    if (lower == QLatin1String("steam")) {
        return MetadataIdType::SteamAppId;
    }
    if (lower == QLatin1String("bangumi")) {
        return MetadataIdType::Bangumi;
    }
    return MetadataIdType::None;
}

int extractYear(const QString& text) {
    static const QRegularExpression kYearRe(QStringLiteral(R"(\b(1\d{3}|20\d{2})\b)"));
    const auto m = kYearRe.match(text);
    if (!m.hasMatch()) {
        return 0;
    }
    bool ok = false;
    const int year = m.captured(1).toInt(&ok);
    return ok ? year : 0;
}

QString normalizePosterPath(const QString& posterPath) {
    QString trimmed = posterPath.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return QString::fromLatin1(kTmdbImageBase) + trimmed;
    }
    return QString::fromLatin1(kTmdbImageBase) + QLatin1Char('/') + trimmed;
}

void appendUniqueAlias(QStringList& aliases, const QString& candidate) {
    const QString trimmed = candidate.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : aliases) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    aliases.append(trimmed);
}

QString cleanOmdbField(const QString& value) {
    QString trimmed = value.trimmed();
    if (trimmed.compare(QLatin1String("N/A"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    return trimmed;
}

std::expected<QJsonObject, QString> parseJsonObject(const QByteArray& json) {
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("JSON parse error: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Expected top-level JSON object"));
    }
    return doc.object();
}

QString serializeMetadataInfo(const MetadataInfo& info) {
    QJsonObject obj;
    obj.insert(QStringLiteral("idType"), idTypeToString(info.idType));
    obj.insert(QStringLiteral("idValue"), info.idValue);
    obj.insert(QStringLiteral("imdbId"), info.imdbId);
    obj.insert(QStringLiteral("tmdbId"), info.tmdbId);
    obj.insert(QStringLiteral("isbn"), info.isbn);
    obj.insert(QStringLiteral("steamAppId"), info.steamAppId);
    obj.insert(QStringLiteral("bangumiId"), info.bangumiId);
    obj.insert(QStringLiteral("title"), info.title);
    obj.insert(QStringLiteral("originalTitle"), info.originalTitle);
    obj.insert(QStringLiteral("year"), info.year);
    obj.insert(QStringLiteral("rating"), info.rating);
    obj.insert(QStringLiteral("posterUrl"), info.posterUrl);
    obj.insert(QStringLiteral("overview"), info.overview);

    QJsonArray genresArr;
    for (const QString& g : info.genres) {
        genresArr.append(g);
    }
    obj.insert(QStringLiteral("genres"), genresArr);

    QJsonArray aliasesArr;
    for (const QString& a : info.searchAliases) {
        aliasesArr.append(a);
    }
    obj.insert(QStringLiteral("searchAliases"), aliasesArr);

    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

std::optional<MetadataInfo> deserializeMetadataInfo(const QString& payloadJson) {
    const auto parsed = parseJsonObject(payloadJson.toUtf8());
    if (!parsed) {
        return std::nullopt;
    }
    const QJsonObject& obj = *parsed;

    MetadataInfo info;
    info.idType = idTypeFromString(obj.value(QStringLiteral("idType")).toString());
    info.idValue = obj.value(QStringLiteral("idValue")).toString();
    info.imdbId = obj.value(QStringLiteral("imdbId")).toString();
    info.tmdbId = obj.value(QStringLiteral("tmdbId")).toString();
    info.isbn = obj.value(QStringLiteral("isbn")).toString();
    info.steamAppId = obj.value(QStringLiteral("steamAppId")).toString();
    info.bangumiId = obj.value(QStringLiteral("bangumiId")).toString();
    info.title = obj.value(QStringLiteral("title")).toString();
    info.originalTitle = obj.value(QStringLiteral("originalTitle")).toString();
    info.year = obj.value(QStringLiteral("year")).toInt(0);
    info.rating = obj.value(QStringLiteral("rating")).toDouble(-1.0);
    info.posterUrl = obj.value(QStringLiteral("posterUrl")).toString();
    info.overview = obj.value(QStringLiteral("overview")).toString();

    for (const auto v : obj.value(QStringLiteral("genres")).toArray()) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty()) {
            info.genres.append(s);
        }
    }
    for (const auto v : obj.value(QStringLiteral("searchAliases")).toArray()) {
        appendUniqueAlias(info.searchAliases, v.toString());
    }

    if (!info.isValid()) {
        return std::nullopt;
    }
    return info;
}

MetadataInfo makeMinimalImdbInfo(const QString& imdbId) {
    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.idValue = imdbId.toLower();
    info.imdbId = imdbId.toLower();
    return info;
}

void populateTmdbCommonFields(const QJsonObject& obj, bool isTv, MetadataInfo& info) {
    const QString titleKey = isTv ? QStringLiteral("name") : QStringLiteral("title");
    const QString origTitleKey = isTv ? QStringLiteral("original_name") : QStringLiteral("original_title");
    const QString dateKey = isTv ? QStringLiteral("first_air_date") : QStringLiteral("release_date");

    info.title = obj.value(titleKey).toString().trimmed();
    info.originalTitle = obj.value(origTitleKey).toString().trimmed();
    info.year = extractYear(obj.value(dateKey).toString());

    const QJsonValue voteVal = obj.value(QStringLiteral("vote_average"));
    if (voteVal.isDouble()) {
        const double vote = voteVal.toDouble(-1.0);
        if (vote > 0.0) {
            info.rating = vote;
        }
    }

    info.posterUrl = normalizePosterPath(obj.value(QStringLiteral("poster_path")).toString());
    info.overview = obj.value(QStringLiteral("overview")).toString().trimmed();

    for (const auto genreVal : obj.value(QStringLiteral("genres")).toArray()) {
        const QString name = genreVal.toObject().value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty()) {
            info.genres.append(name);
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);
    appendUniqueAlias(info.searchAliases, info.originalTitle);
}

} // namespace

MetadataResolver::MetadataResolver(HttpClient& http, AppDatabase& db)
    : m_http(http), m_db(db), m_alive(std::make_shared<bool>(true)) {}

MetadataResolver::~MetadataResolver() {
    *m_alive = false;
}

QString MetadataResolver::makeCacheKey(const ParsedMetadataId& id) {
    if (!id.isValid()) {
        return {};
    }
    return idTypeToString(id.type) + QLatin1Char(':') + id.normalizedId.trimmed().toLower();
}

std::optional<MetadataInfo> MetadataResolver::loadFromCache(const QString& key) const {
    const QString trimmedKey = key.trimmed();
    if (trimmedKey.isEmpty() || !m_db.isOpen()) {
        return std::nullopt;
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("SELECT payload_json, expires_at FROM metadata_cache WHERE cache_key = :key LIMIT 1"));
    query.bindValue(QStringLiteral(":key"), trimmedKey);
    if (!query.exec() || !query.next()) {
        return std::nullopt;
    }

    const QString payloadJson = query.value(0).toString();
    const QString expiresAtStr = query.value(1).toString().trimmed();

    if (!expiresAtStr.isEmpty()) {
        const QDateTime expiresAt = QDateTime::fromString(expiresAtStr, Qt::ISODate);
        if (expiresAt.isValid() && expiresAt < QDateTime::currentDateTimeUtc()) {
            QSqlQuery deleteQuery(m_db.database());
            deleteQuery.prepare(QStringLiteral("DELETE FROM metadata_cache WHERE cache_key = :key"));
            deleteQuery.bindValue(QStringLiteral(":key"), trimmedKey);
            deleteQuery.exec();
            return std::nullopt;
        }
    }

    return deserializeMetadataInfo(payloadJson);
}

bool MetadataResolver::saveToCache(const QString& key, const MetadataInfo& info) {
    const QString trimmedKey = key.trimmed();
    if (trimmedKey.isEmpty() || !info.isValid() || !m_db.isOpen()) {
        return false;
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const QDateTime expiresUtc = nowUtc.addDays(kCacheTtlDays);

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral(R"SQL(
        INSERT INTO metadata_cache (cache_key, id_type, id_value, payload_json, updated_at, expires_at)
        VALUES (:cache_key, :id_type, :id_value, :payload_json, :updated_at, :expires_at)
        ON CONFLICT(cache_key) DO UPDATE SET
            id_type = excluded.id_type,
            id_value = excluded.id_value,
            payload_json = excluded.payload_json,
            updated_at = excluded.updated_at,
            expires_at = excluded.expires_at
    )SQL"));
    query.bindValue(QStringLiteral(":cache_key"), trimmedKey);
    query.bindValue(QStringLiteral(":id_type"), idTypeToString(info.idType));
    query.bindValue(QStringLiteral(":id_value"), info.idValue.isNull() ? QStringLiteral("") : info.idValue);
    query.bindValue(QStringLiteral(":payload_json"), serializeMetadataInfo(info));
    query.bindValue(QStringLiteral(":updated_at"), nowUtc.toString(Qt::ISODate));
    query.bindValue(QStringLiteral(":expires_at"), expiresUtc.toString(Qt::ISODate));
    return query.exec();
}

bool MetadataResolver::clearCache() {
    if (!m_db.isOpen()) {
        return false;
    }
    QSqlQuery query(m_db.database());
    return query.exec(QStringLiteral("DELETE FROM metadata_cache"));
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
        callback(std::move(*cached));
        return;
    }

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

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
        const RequestOptions opts = buildTmdbRequestOptions(key);
        m_http.get(url, opts, context,
                   [this, alive, hasContext, contextGuard, cacheKey, tmdbId = id.normalizedId,
                    cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                       if (!*alive || (hasContext && contextGuard.isNull())) {
                           return;
                       }
                       if (!response) {
                           cb(std::unexpected(response.error()));
                           return;
                       }
                       if (!response->isSuccess()) {
                           cb(std::unexpected(
                               QStringLiteral("TMDb movie request failed (HTTP %1)").arg(response->statusCode)));
                           return;
                       }
                       auto parsed = parseTmdbMovieJson(response->body, tmdbId);
                       if (parsed) {
                           saveToCache(cacheKey, *parsed);
                       }
                       cb(std::move(parsed));
                   });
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
        const RequestOptions opts = buildTmdbRequestOptions(key);
        m_http.get(
            url, opts, context,
            [this, alive, hasContext, contextGuard, cacheKey, tmdbId = id.normalizedId,
             cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                if (!*alive || (hasContext && contextGuard.isNull())) {
                    return;
                }
                if (!response) {
                    cb(std::unexpected(response.error()));
                    return;
                }
                if (!response->isSuccess()) {
                    cb(std::unexpected(QStringLiteral("TMDb TV request failed (HTTP %1)").arg(response->statusCode)));
                    return;
                }
                auto parsed = parseTmdbTvJson(response->body, tmdbId);
                if (parsed) {
                    saveToCache(cacheKey, *parsed);
                }
                cb(std::move(parsed));
            });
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
                   [this, alive, hasContext, contextGuard, cacheKey, isbn = id.normalizedId,
                    cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                       if (!*alive || (hasContext && contextGuard.isNull())) {
                           return;
                       }
                       if (!response) {
                           cb(std::unexpected(response.error()));
                           return;
                       }
                       if (!response->isSuccess()) {
                           cb(std::unexpected(
                               QStringLiteral("OpenLibrary request failed (HTTP %1)").arg(response->statusCode)));
                           return;
                       }
                       auto parsed = parseOpenLibraryJson(response->body, isbn);
                       if (parsed) {
                           saveToCache(cacheKey, *parsed);
                       }
                       cb(std::move(parsed));
                   });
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
                   [this, alive, hasContext, contextGuard, cacheKey, appId = id.normalizedId,
                    cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                       if (!*alive || (hasContext && contextGuard.isNull())) {
                           return;
                       }
                       if (!response) {
                           cb(std::unexpected(response.error()));
                           return;
                       }
                       if (!response->isSuccess()) {
                           cb(std::unexpected(
                               QStringLiteral("Steam Store request failed (HTTP %1)").arg(response->statusCode)));
                           return;
                       }
                       auto parsed = parseSteamAppDetailsJson(response->body, appId);
                       if (parsed) {
                           saveToCache(cacheKey, *parsed);
                       }
                       cb(std::move(parsed));
                   });
        return;
    }

    case MetadataIdType::Bangumi: {
        const QUrl url(QStringLiteral("https://api.bgm.tv/v0/subjects/%1").arg(id.normalizedId));

        RequestOptions opts;
        opts.headers.insert("Accept", "application/json");
        opts.headers.insert("User-Agent", "BTSearcher/1.0 (https://github.com/btsearcher)");

        m_http.get(
            url, opts, context,
            [this, alive, hasContext, contextGuard, cacheKey, subjectId = id.normalizedId,
             cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                if (!*alive || (hasContext && contextGuard.isNull())) {
                    return;
                }
                if (!response) {
                    cb(std::unexpected(response.error()));
                    return;
                }
                if (!response->isSuccess()) {
                    cb(std::unexpected(QStringLiteral("Bangumi request failed (HTTP %1)").arg(response->statusCode)));
                    return;
                }
                auto parsed = parseBangumiSubjectJson(response->body, subjectId);
                if (parsed) {
                    saveToCache(cacheKey, *parsed);
                }
                cb(std::move(parsed));
            });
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
    const RequestOptions opts = buildTmdbRequestOptions(tmdbApiKey);

    const auto alive = m_alive;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    m_http.get(url, opts, context,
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
                   // Graceful fallback: always return minimal valid MetadataInfo carrying imdbId
                   // so IMDb-native torrent sites still work even when metadata APIs fail.
                   cb(makeMinimalImdbInfo(imdbId));
               });
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbMovieJson(const QByteArray& json,
                                                                          const QString& fallbackTmdbId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    if (obj.contains(QStringLiteral("success")) && !obj.value(QStringLiteral("success")).toBool(true)) {
        const QString msg =
            obj.value(QStringLiteral("status_message")).toString(QStringLiteral("TMDb movie API returned error"));
        return std::unexpected(msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbMovie;

    const qint64 numericId = obj.value(QStringLiteral("id")).toInteger(0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId = obj.value(QStringLiteral("imdb_id")).toString().trimmed().toLower();
    if (imdbId.isEmpty()) {
        imdbId = obj.value(QStringLiteral("external_ids"))
                     .toObject()
                     .value(QStringLiteral("imdb_id"))
                     .toString()
                     .trimmed()
                     .toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, false, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("TMDb movie JSON missing title and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbTvJson(const QByteArray& json,
                                                                       const QString& fallbackTmdbId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    if (obj.contains(QStringLiteral("success")) && !obj.value(QStringLiteral("success")).toBool(true)) {
        const QString msg =
            obj.value(QStringLiteral("status_message")).toString(QStringLiteral("TMDb TV API returned error"));
        return std::unexpected(msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbTv;

    const qint64 numericId = obj.value(QStringLiteral("id")).toInteger(0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId = obj.value(QStringLiteral("external_ids"))
                         .toObject()
                         .value(QStringLiteral("imdb_id"))
                         .toString()
                         .trimmed()
                         .toLower();
    if (imdbId.isEmpty()) {
        imdbId = obj.value(QStringLiteral("imdb_id")).toString().trimmed().toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, true, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("TMDb TV JSON missing name and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseTmdbFindJson(const QByteArray& json,
                                                                         const QString& imdbId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    if (obj.contains(QStringLiteral("success")) && !obj.value(QStringLiteral("success")).toBool(true)) {
        const QString msg =
            obj.value(QStringLiteral("status_message")).toString(QStringLiteral("TMDb find API returned error"));
        return std::unexpected(msg);
    }

    const QJsonArray movies = obj.value(QStringLiteral("movie_results")).toArray();
    const QJsonArray tvShows = obj.value(QStringLiteral("tv_results")).toArray();

    bool isTv = false;
    QJsonObject matched;
    if (!movies.isEmpty() && movies.first().isObject()) {
        matched = movies.first().toObject();
        isTv = false;
    } else if (!tvShows.isEmpty() && tvShows.first().isObject()) {
        matched = tvShows.first().toObject();
        isTv = true;
    } else {
        return std::unexpected(QStringLiteral("No TMDb movie or TV result found"));
    }

    MetadataInfo info;
    const QString normalizedImdb = imdbId.trimmed().toLower();
    const qint64 numericId = matched.value(QStringLiteral("id")).toInteger(0);
    if (numericId > 0) {
        info.tmdbId = QString::number(numericId);
    }
    info.imdbId = normalizedImdb;

    if (!normalizedImdb.isEmpty()) {
        info.idType = MetadataIdType::Imdb;
        info.idValue = normalizedImdb;
    } else {
        info.idType = isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie;
        info.idValue = info.tmdbId;
    }

    populateTmdbCommonFields(matched, isTv, info);
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseOmdbJson(const QByteArray& json,
                                                                     const QString& fallbackImdbId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    const QString responseFlag = obj.value(QStringLiteral("Response")).toString().trimmed();
    if (responseFlag.compare(QLatin1String("False"), Qt::CaseInsensitive) == 0) {
        const QString err = obj.value(QStringLiteral("Error")).toString(QStringLiteral("OMDb returned Response=False"));
        return std::unexpected(err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = cleanOmdbField(obj.value(QStringLiteral("imdbID")).toString()).toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = fallbackImdbId.trimmed().toLower();
    }
    info.idValue = info.imdbId;

    info.title = cleanOmdbField(obj.value(QStringLiteral("Title")).toString());
    info.year = extractYear(cleanOmdbField(obj.value(QStringLiteral("Year")).toString()));

    const QString ratingStr = cleanOmdbField(obj.value(QStringLiteral("imdbRating")).toString());
    if (!ratingStr.isEmpty()) {
        bool ok = false;
        const double parsedRating = ratingStr.toDouble(&ok);
        if (ok && parsedRating >= 0.0) {
            info.rating = parsedRating;
        }
    }

    info.posterUrl = cleanOmdbField(obj.value(QStringLiteral("Poster")).toString());
    info.overview = cleanOmdbField(obj.value(QStringLiteral("Plot")).toString());

    const QString genreStr = cleanOmdbField(obj.value(QStringLiteral("Genre")).toString());
    if (!genreStr.isEmpty()) {
        for (const QString& part : genreStr.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) {
                info.genres.append(trimmed);
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty() && info.imdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("OMDb JSON missing Title and imdbID"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseImdbSuggestionJson(const QByteArray& json,
                                                                               const QString& imdbId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    const QJsonArray items = obj.value(QStringLiteral("d")).toArray();
    if (items.isEmpty()) {
        return std::unexpected(QStringLiteral("IMDb suggestion JSON contains no results"));
    }

    const QString targetId = imdbId.trimmed().toLower();
    QJsonObject chosen;
    for (const auto val : items) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject item = val.toObject();
        const QString itemId = item.value(QStringLiteral("id")).toString().trimmed().toLower();
        if (!targetId.isEmpty() && itemId == targetId) {
            chosen = item;
            break;
        }
        if (chosen.isEmpty() && !item.value(QStringLiteral("l")).toString().trimmed().isEmpty()) {
            chosen = item;
        }
    }

    if (chosen.isEmpty()) {
        return std::unexpected(QStringLiteral("IMDb suggestion JSON has no usable entry"));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = chosen.value(QStringLiteral("id")).toString().trimmed().toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = targetId;
    }
    info.idValue = info.imdbId;

    info.title = chosen.value(QStringLiteral("l")).toString().trimmed();
    info.year = chosen.value(QStringLiteral("y")).toInt(0);
    info.posterUrl =
        chosen.value(QStringLiteral("i")).toObject().value(QStringLiteral("imageUrl")).toString().trimmed();
    info.overview = chosen.value(QStringLiteral("s")).toString().trimmed();
    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("IMDb suggestion entry missing title"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseOpenLibraryJson(const QByteArray& json,
                                                                            const QString& isbn) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& root = *objExp;
    if (root.isEmpty()) {
        return std::unexpected(QStringLiteral("OpenLibrary returned no book for ISBN"));
    }

    QString matchedKey;
    QJsonObject book;
    const QString expectedKey = QStringLiteral("ISBN:") + isbn.trimmed();
    if (!isbn.trimmed().isEmpty() && root.value(expectedKey).isObject()) {
        matchedKey = expectedKey;
        book = root.value(expectedKey).toObject();
    } else {
        for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
            if (it.value().isObject()) {
                matchedKey = it.key();
                book = it.value().toObject();
                break;
            }
        }
    }

    if (book.isEmpty()) {
        return std::unexpected(QStringLiteral("OpenLibrary book entry is empty"));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Isbn;
    info.isbn = isbn.trimmed();
    if (info.isbn.isEmpty() && matchedKey.startsWith(QLatin1String("ISBN:"), Qt::CaseInsensitive)) {
        info.isbn = matchedKey.mid(5).trimmed();
    }
    info.idValue = info.isbn;

    info.title = book.value(QStringLiteral("title")).toString().trimmed();
    const QString subtitle = book.value(QStringLiteral("subtitle")).toString().trimmed();
    info.year = extractYear(book.value(QStringLiteral("publish_date")).toString());

    const QJsonObject cover = book.value(QStringLiteral("cover")).toObject();
    info.posterUrl = cover.value(QStringLiteral("large")).toString().trimmed();
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = cover.value(QStringLiteral("medium")).toString().trimmed();
    }
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = cover.value(QStringLiteral("small")).toString().trimmed();
    }

    QStringList authors;
    for (const auto authorVal : book.value(QStringLiteral("authors")).toArray()) {
        const QString name = authorVal.toObject().value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty()) {
            authors.append(name);
        }
    }

    const QJsonValue notesVal = book.value(QStringLiteral("notes"));
    if (notesVal.isString()) {
        info.overview = notesVal.toString().trimmed();
    } else if (notesVal.isObject()) {
        info.overview = notesVal.toObject().value(QStringLiteral("value")).toString().trimmed();
    }
    if (info.overview.isEmpty()) {
        const QJsonArray excerpts = book.value(QStringLiteral("excerpts")).toArray();
        if (!excerpts.isEmpty()) {
            info.overview = excerpts.first().toObject().value(QStringLiteral("text")).toString().trimmed();
        }
    }
    if (info.overview.isEmpty() && !authors.isEmpty()) {
        info.overview = QStringLiteral("By %1").arg(authors.join(QStringLiteral(", ")));
    }

    int subjectCount = 0;
    for (const auto subjVal : book.value(QStringLiteral("subjects")).toArray()) {
        const QString name = subjVal.toObject().value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty()) {
            info.genres.append(name);
            if (++subjectCount >= 5) {
                break;
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);
    if (!info.title.isEmpty() && !subtitle.isEmpty()) {
        appendUniqueAlias(info.searchAliases, info.title + QStringLiteral(": ") + subtitle);
    }
    if (!info.title.isEmpty() && !authors.isEmpty()) {
        appendUniqueAlias(info.searchAliases, info.title + QLatin1Char(' ') + authors.first());
    }

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("OpenLibrary book entry missing title"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseSteamAppDetailsJson(const QByteArray& json,
                                                                                const QString& appId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& root = *objExp;
    if (root.isEmpty()) {
        return std::unexpected(QStringLiteral("Steam appdetails JSON is empty"));
    }

    QString matchedKey;
    QJsonObject entry;
    const QString trimmedAppId = appId.trimmed();
    if (!trimmedAppId.isEmpty() && root.value(trimmedAppId).isObject()) {
        matchedKey = trimmedAppId;
        entry = root.value(trimmedAppId).toObject();
    } else {
        for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
            if (it.value().isObject()) {
                matchedKey = it.key();
                entry = it.value().toObject();
                break;
            }
        }
    }

    if (entry.isEmpty() || !entry.value(QStringLiteral("success")).toBool(false)) {
        return std::unexpected(QStringLiteral("Steam appdetails returned success=false"));
    }

    const QJsonObject data = entry.value(QStringLiteral("data")).toObject();
    if (data.isEmpty()) {
        return std::unexpected(QStringLiteral("Steam appdetails missing data object"));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::SteamAppId;
    const qint64 numericAppId = data.value(QStringLiteral("steam_appid")).toInteger(0);
    if (numericAppId > 0) {
        info.steamAppId = QString::number(numericAppId);
    } else if (!trimmedAppId.isEmpty()) {
        info.steamAppId = trimmedAppId;
    } else {
        info.steamAppId = matchedKey;
    }
    info.idValue = info.steamAppId;

    info.title = data.value(QStringLiteral("name")).toString().trimmed();
    info.year =
        extractYear(data.value(QStringLiteral("release_date")).toObject().value(QStringLiteral("date")).toString());

    const int metacritic = data.value(QStringLiteral("metacritic")).toObject().value(QStringLiteral("score")).toInt(0);
    if (metacritic > 0) {
        info.rating = static_cast<double>(metacritic) / 10.0;
    }

    info.posterUrl = data.value(QStringLiteral("header_image")).toString().trimmed();
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = data.value(QStringLiteral("capsule_image")).toString().trimmed();
    }
    info.overview = data.value(QStringLiteral("short_description")).toString().trimmed();

    for (const auto genreVal : data.value(QStringLiteral("genres")).toArray()) {
        const QString desc = genreVal.toObject().value(QStringLiteral("description")).toString().trimmed();
        if (!desc.isEmpty()) {
            info.genres.append(desc);
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("Steam appdetails missing name"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataResolver::parseBangumiSubjectJson(const QByteArray& json,
                                                                               const QString& fallbackId) {
    auto objExp = parseJsonObject(json);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const QJsonObject& obj = *objExp;

    if (!obj.contains(QStringLiteral("id")) && !obj.contains(QStringLiteral("name")) &&
        !obj.contains(QStringLiteral("name_cn"))) {
        const QString err =
            obj.value(QStringLiteral("description")).toString(QStringLiteral("Bangumi subject not found"));
        return std::unexpected(err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Bangumi;

    const qint64 numericId = obj.value(QStringLiteral("id")).toInteger(0);
    info.bangumiId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.bangumiId;

    const QString nameCn = obj.value(QStringLiteral("name_cn")).toString().trimmed();
    const QString nameOrig = obj.value(QStringLiteral("name")).toString().trimmed();
    info.title = !nameCn.isEmpty() ? nameCn : nameOrig;
    info.originalTitle = nameOrig;

    info.year = extractYear(obj.value(QStringLiteral("date")).toString());

    const QJsonValue scoreVal = obj.value(QStringLiteral("rating")).toObject().value(QStringLiteral("score"));
    if (scoreVal.isDouble()) {
        const double score = scoreVal.toDouble(-1.0);
        if (score > 0.0) {
            info.rating = score;
        }
    }

    const QJsonObject images = obj.value(QStringLiteral("images")).toObject();
    info.posterUrl = images.value(QStringLiteral("common")).toString().trimmed();
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = images.value(QStringLiteral("medium")).toString().trimmed();
    }
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = images.value(QStringLiteral("large")).toString().trimmed();
    }

    QString summary = obj.value(QStringLiteral("summary")).toString();
    summary.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    info.overview = summary.trimmed();

    int tagCount = 0;
    for (const auto tagVal : obj.value(QStringLiteral("tags")).toArray()) {
        const QString tagName = tagVal.toObject().value(QStringLiteral("name")).toString().trimmed();
        if (!tagName.isEmpty() && !info.genres.contains(tagName, Qt::CaseInsensitive)) {
            info.genres.append(tagName);
            if (++tagCount >= 6) {
                break;
            }
        }
    }

    appendUniqueAlias(info.searchAliases, nameCn);
    appendUniqueAlias(info.searchAliases, nameOrig);

    for (const auto entryVal : obj.value(QStringLiteral("infobox")).toArray()) {
        const QJsonObject entry = entryVal.toObject();
        if (entry.value(QStringLiteral("key")).toString().trimmed() != QStringLiteral("别名")) {
            continue;
        }
        const QJsonValue aliasVal = entry.value(QStringLiteral("value"));
        if (aliasVal.isString()) {
            appendUniqueAlias(info.searchAliases, aliasVal.toString());
        } else if (aliasVal.isArray()) {
            for (const auto item : aliasVal.toArray()) {
                if (item.isObject()) {
                    appendUniqueAlias(info.searchAliases, item.toObject().value(QStringLiteral("v")).toString());
                } else if (item.isString()) {
                    appendUniqueAlias(info.searchAliases, item.toString());
                }
            }
        }
    }

    if (info.title.isEmpty() && info.bangumiId.isEmpty()) {
        return std::unexpected(QStringLiteral("Bangumi subject JSON missing title and id"));
    }
    return info;
}

} // namespace btsearcher

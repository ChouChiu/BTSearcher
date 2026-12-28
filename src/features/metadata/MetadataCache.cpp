// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataCache.h"

#include "shared/domain/JsonUtils.h"
#include "shared/domain/TorrentResult.h"
#include "shared/logging/Logger.h"

#include <QDateTime>

#include <nlohmann/json.hpp>

#include <SQLiteCpp/Exception.h>
#include <SQLiteCpp/Statement.h>
#include <string>

namespace btsearcher {
namespace {

using nlohmann::json;

QString mediaKindToString(MetadataMediaKind kind) {
    switch (kind) {
    case MetadataMediaKind::Movie:
        return QStringLiteral("movie");
    case MetadataMediaKind::TvSeries:
        return QStringLiteral("tv_series");
    case MetadataMediaKind::Book:
        return QStringLiteral("book");
    case MetadataMediaKind::Anime:
        return QStringLiteral("anime");
    case MetadataMediaKind::Game:
        return QStringLiteral("game");
    case MetadataMediaKind::Music:
        return QStringLiteral("music");
    case MetadataMediaKind::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

MetadataMediaKind mediaKindFromString(const QString& value) {
    const QString lower = value.trimmed().toLower();
    if (lower == QLatin1String("movie")) {
        return MetadataMediaKind::Movie;
    }
    if (lower == QLatin1String("tv_series")) {
        return MetadataMediaKind::TvSeries;
    }
    if (lower == QLatin1String("book")) {
        return MetadataMediaKind::Book;
    }
    if (lower == QLatin1String("anime")) {
        return MetadataMediaKind::Anime;
    }
    if (lower == QLatin1String("game")) {
        return MetadataMediaKind::Game;
    }
    if (lower == QLatin1String("music")) {
        return MetadataMediaKind::Music;
    }
    return MetadataMediaKind::Unknown;
}

QString serializeMetadataInfo(const MetadataInfo& info) {
    json obj = {
        {"idType", MetadataCache::idTypeToString(info.idType).toStdString()},
        {"idValue", info.idValue.toStdString()},
        {"imdbId", info.imdbId.toStdString()},
        {"tmdbId", info.tmdbId.toStdString()},
        {"isbn", info.isbn.toStdString()},
        {"steamAppId", info.steamAppId.toStdString()},
        {"bangumiId", info.bangumiId.toStdString()},
        {"anilistId", info.anilistId.toStdString()},
        {"vndbId", info.vndbId.toStdString()},
        {"doubanId", info.doubanId.toStdString()},
        {"tvmazeId", info.tvmazeId.toStdString()},
        {"deezerId", info.deezerId.toStdString()},
        {"itunesId", info.itunesId.toStdString()},
        {"openLibraryId", info.openLibraryId.toStdString()},
        {"mangaDexId", info.mangaDexId.toStdString()},
        {"artistName", info.artistName.toStdString()},
        {"musicSourceUrl", info.musicSourceUrl.toStdString()},
        {"mediaKind", mediaKindToString(info.mediaKind).toStdString()},
        {"title", info.title.toStdString()},
        {"originalTitle", info.originalTitle.toStdString()},
        {"year", info.year},
        {"rating", info.rating},
        {"posterUrl", info.posterUrl.toStdString()},
        {"overview", info.overview.toStdString()},
    };

    json genres = json::array();
    for (const QString& g : info.genres) {
        genres.push_back(g.toStdString());
    }
    obj["genres"] = std::move(genres);

    json aliases = json::array();
    for (const QString& a : info.searchAliases) {
        aliases.push_back(a.toStdString());
    }
    obj["searchAliases"] = std::move(aliases);

    return QString::fromStdString(obj.dump());
}

std::optional<MetadataInfo> deserializeMetadataInfo(const QString& payloadJson) {
    const json parsed = json::parse(payloadJson.toStdString(), nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return std::nullopt;
    }

    MetadataInfo info;
    info.idType = MetadataCache::idTypeFromString(jsonString(parsed, "idType"));
    info.idValue = jsonString(parsed, "idValue");
    info.imdbId = jsonString(parsed, "imdbId");
    info.tmdbId = jsonString(parsed, "tmdbId");
    info.isbn = jsonString(parsed, "isbn");
    info.steamAppId = jsonString(parsed, "steamAppId");
    info.bangumiId = jsonString(parsed, "bangumiId");
    info.anilistId = jsonString(parsed, "anilistId");
    info.vndbId = jsonString(parsed, "vndbId");
    info.doubanId = jsonString(parsed, "doubanId");
    info.tvmazeId = jsonString(parsed, "tvmazeId");
    info.deezerId = jsonString(parsed, "deezerId");
    info.itunesId = jsonString(parsed, "itunesId");
    info.openLibraryId = jsonString(parsed, "openLibraryId");
    info.mangaDexId = jsonString(parsed, "mangaDexId");
    info.artistName = jsonString(parsed, "artistName");
    info.musicSourceUrl = jsonString(parsed, "musicSourceUrl");
    info.mediaKind = mediaKindFromString(jsonString(parsed, "mediaKind"));
    info.title = jsonString(parsed, "title");
    info.originalTitle = jsonString(parsed, "originalTitle");
    info.year = jsonInt(parsed, "year", 0);
    info.rating = jsonDouble(parsed, "rating", -1.0);
    info.posterUrl = jsonString(parsed, "posterUrl");
    info.overview = jsonString(parsed, "overview");

    if (parsed.contains("genres") && parsed["genres"].is_array()) {
        for (const auto& item : parsed["genres"]) {
            if (item.is_string()) {
                const QString g = jsonString(item).trimmed();
                if (!g.isEmpty()) {
                    info.genres.append(g);
                }
            }
        }
    }
    if (parsed.contains("searchAliases") && parsed["searchAliases"].is_array()) {
        for (const auto& item : parsed["searchAliases"]) {
            if (item.is_string()) {
                appendUniqueCaseInsensitive(info.searchAliases, jsonString(item));
            }
        }
    }

    if (!info.isValid()) {
        return std::nullopt;
    }
    return info;
}

} // namespace

MetadataCache::MetadataCache(AppDatabase& db) : m_db(db) {}

QString MetadataCache::idTypeToString(MetadataIdType type) {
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
    case MetadataIdType::AniList:
        return QStringLiteral("anilist");
    case MetadataIdType::Vndb:
        return QStringLiteral("vndb");
    case MetadataIdType::Douban:
        return QStringLiteral("douban");
    case MetadataIdType::TvMaze:
        return QStringLiteral("tvmaze");
    case MetadataIdType::Deezer:
        return QStringLiteral("deezer");
    case MetadataIdType::Itunes:
        return QStringLiteral("itunes");
    case MetadataIdType::MusicQuery:
        return QStringLiteral("music_query");
    case MetadataIdType::OpenLibrary:
        return QStringLiteral("openlibrary");
    case MetadataIdType::MangaDex:
        return QStringLiteral("mangadex");
    case MetadataIdType::None:
        break;
    }
    return QStringLiteral("none");
}

MetadataIdType MetadataCache::idTypeFromString(const QString& value) {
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
    if (lower == QLatin1String("anilist")) {
        return MetadataIdType::AniList;
    }
    if (lower == QLatin1String("vndb")) {
        return MetadataIdType::Vndb;
    }
    if (lower == QLatin1String("douban")) {
        return MetadataIdType::Douban;
    }
    if (lower == QLatin1String("tvmaze")) {
        return MetadataIdType::TvMaze;
    }
    if (lower == QLatin1String("deezer")) {
        return MetadataIdType::Deezer;
    }
    if (lower == QLatin1String("itunes")) {
        return MetadataIdType::Itunes;
    }
    if (lower == QLatin1String("music_query")) {
        return MetadataIdType::MusicQuery;
    }
    if (lower == QLatin1String("openlibrary")) {
        return MetadataIdType::OpenLibrary;
    }
    if (lower == QLatin1String("mangadex")) {
        return MetadataIdType::MangaDex;
    }
    return MetadataIdType::None;
}

QString MetadataCache::makeCacheKey(const ParsedMetadataId& id) {
    if (!id.isValid()) {
        return {};
    }
    if (id.type == MetadataIdType::Douban) {
        if (id.mediaKindHint == MetadataMediaKind::Book) {
            return QStringLiteral("douban:book:") + id.normalizedId.trimmed().toLower();
        }
        if (id.mediaKindHint == MetadataMediaKind::Music) {
            return QStringLiteral("douban:music:") + id.normalizedId.trimmed().toLower();
        }
    }
    return idTypeToString(id.type) + QLatin1Char(':') + id.normalizedId.trimmed().toLower();
}

std::optional<MetadataInfo> MetadataCache::load(const QString& key) const {
    const QString trimmedKey = key.trimmed();
    if (trimmedKey.isEmpty() || !m_db.isOpen()) {
        return std::nullopt;
    }

    try {
        SQLite::Statement query(m_db.database(),
                                "SELECT payload_json, expires_at FROM metadata_cache WHERE cache_key = ? LIMIT 1");
        query.bind(1, trimmedKey.toStdString());
        if (!query.executeStep()) {
            return std::nullopt;
        }

        const QString payloadJson = QString::fromUtf8(query.getColumn(0).getString());
        const QString expiresAtStr = QString::fromUtf8(query.getColumn(1).getString()).trimmed();

        if (!expiresAtStr.isEmpty()) {
            const QDateTime expiresAt = QDateTime::fromString(expiresAtStr, Qt::ISODate);
            if (expiresAt.isValid() && expiresAt < QDateTime::currentDateTimeUtc()) {
                SQLite::Statement deleteQuery(m_db.database(), "DELETE FROM metadata_cache WHERE cache_key = ?");
                deleteQuery.bind(1, trimmedKey.toStdString());
                deleteQuery.exec();
                return std::nullopt;
            }
        }

        return deserializeMetadataInfo(payloadJson);
    } catch (const std::exception& ex) {
        Logger::warn(QStringLiteral("MetadataCache"),
                     QStringLiteral("Failed to load cache entry %1: %2").arg(trimmedKey, QString::fromUtf8(ex.what())));
        return std::nullopt;
    }
}

bool MetadataCache::save(const QString& key, const MetadataInfo& info, int ttlDays) {
    const QString trimmedKey = key.trimmed();
    if (trimmedKey.isEmpty() || !info.isValid() || !m_db.isOpen()) {
        return false;
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const QDateTime expiresUtc = nowUtc.addDays(ttlDays);

    try {
        SQLite::Statement query(m_db.database(), R"SQL(
            INSERT INTO metadata_cache (cache_key, id_type, id_value, payload_json, updated_at, expires_at)
            VALUES (?, ?, ?, ?, ?, ?)
            ON CONFLICT(cache_key) DO UPDATE SET
                id_type = excluded.id_type,
                id_value = excluded.id_value,
                payload_json = excluded.payload_json,
                updated_at = excluded.updated_at,
                expires_at = excluded.expires_at
        )SQL");
        query.bind(1, trimmedKey.toStdString());
        query.bind(2, idTypeToString(info.idType).toStdString());
        query.bind(3, info.idValue.toStdString());
        query.bind(4, serializeMetadataInfo(info).toStdString());
        query.bind(5, nowUtc.toString(Qt::ISODate).toStdString());
        query.bind(6, expiresUtc.toString(Qt::ISODate).toStdString());
        query.exec();
        return true;
    } catch (const std::exception& ex) {
        Logger::warn(QStringLiteral("MetadataCache"),
                     QStringLiteral("Failed to save cache entry %1: %2").arg(trimmedKey, QString::fromUtf8(ex.what())));
        return false;
    }
}

bool MetadataCache::clear() {
    if (!m_db.isOpen()) {
        return false;
    }
    try {
        m_db.database().exec("DELETE FROM metadata_cache");
        return true;
    } catch (const std::exception& ex) {
        Logger::warn(QStringLiteral("MetadataCache"),
                     QStringLiteral("Failed to clear metadata cache: %1").arg(QString::fromUtf8(ex.what())));
        return false;
    }
}

} // namespace btsearcher

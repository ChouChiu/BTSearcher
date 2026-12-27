// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataCache.h"

#include "shared/logging/Logger.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <nlohmann/json.hpp>

#include <string>

namespace btsearcher {
namespace {

using nlohmann::json;

QString jsonString(const json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) {
        return {};
    }
    return QString::fromStdString(it->get<std::string>());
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
    info.title = jsonString(parsed, "title");
    info.originalTitle = jsonString(parsed, "originalTitle");
    if (parsed.contains("year") && parsed["year"].is_number_integer()) {
        info.year = parsed["year"].get<int>();
    }
    if (parsed.contains("rating") && parsed["rating"].is_number()) {
        info.rating = parsed["rating"].get<double>();
    }
    info.posterUrl = jsonString(parsed, "posterUrl");
    info.overview = jsonString(parsed, "overview");

    if (parsed.contains("genres") && parsed["genres"].is_array()) {
        for (const auto& item : parsed["genres"]) {
            if (item.is_string()) {
                const QString g = QString::fromStdString(item.get<std::string>()).trimmed();
                if (!g.isEmpty()) {
                    info.genres.append(g);
                }
            }
        }
    }
    if (parsed.contains("searchAliases") && parsed["searchAliases"].is_array()) {
        for (const auto& item : parsed["searchAliases"]) {
            if (item.is_string()) {
                appendUniqueAlias(info.searchAliases, QString::fromStdString(item.get<std::string>()));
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
    return MetadataIdType::None;
}

QString MetadataCache::makeCacheKey(const ParsedMetadataId& id) {
    if (!id.isValid()) {
        return {};
    }
    return idTypeToString(id.type) + QLatin1Char(':') + id.normalizedId.trimmed().toLower();
}

std::optional<MetadataInfo> MetadataCache::load(const QString& key) const {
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
            if (!deleteQuery.exec()) {
                Logger::warn(QStringLiteral("MetadataCache"),
                             QStringLiteral("Failed to prune expired cache entry %1: %2")
                                 .arg(trimmedKey, deleteQuery.lastError().text()));
            }
            return std::nullopt;
        }
    }

    return deserializeMetadataInfo(payloadJson);
}

bool MetadataCache::save(const QString& key, const MetadataInfo& info, int ttlDays) {
    const QString trimmedKey = key.trimmed();
    if (trimmedKey.isEmpty() || !info.isValid() || !m_db.isOpen()) {
        return false;
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const QDateTime expiresUtc = nowUtc.addDays(ttlDays);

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

    if (!query.exec()) {
        Logger::warn(QStringLiteral("MetadataCache"),
                     QStringLiteral("Failed to save cache entry %1: %2").arg(trimmedKey, query.lastError().text()));
        return false;
    }
    return true;
}

bool MetadataCache::clear() {
    if (!m_db.isOpen()) {
        return false;
    }
    QSqlQuery query(m_db.database());
    if (!query.exec(QStringLiteral("DELETE FROM metadata_cache"))) {
        Logger::warn(QStringLiteral("MetadataCache"),
                     QStringLiteral("Failed to clear metadata cache: %1").arg(query.lastError().text()));
        return false;
    }
    return true;
}

} // namespace btsearcher

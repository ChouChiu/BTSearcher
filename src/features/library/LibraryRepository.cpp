// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/LibraryRepository.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace btsearcher {
namespace {

QString nonNull(const QString& value) {
    return value.isNull() ? QStringLiteral("") : value;
}

QDateTime parseIsoDateTime(const QString& value) {
    if (value.isEmpty()) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(value, Qt::ISODate);
    }
    return dt;
}

QString serializeTags(const QStringList& tags) {
    const QJsonArray arr = QJsonArray::fromStringList(tags);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

QStringList deserializeTags(const QString& json) {
    if (json.isEmpty()) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray()) {
        return {};
    }
    QStringList tags;
    const QJsonArray arr = doc.array();
    tags.reserve(arr.size());
    for (const QJsonValue& val : arr) {
        if (val.isString()) {
            tags.append(val.toString());
        }
    }
    return tags;
}

} // namespace

LibraryRepository::LibraryRepository(AppDatabase& db)
    : m_db(db) {}

std::expected<void, QString> LibraryRepository::ensureHistorySchema() const {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    const QString connName = m_db.connectionName();
    if (!connName.isEmpty() && m_ensuredHistoryConnection == connName) {
        return {};
    }

    QSqlDatabase db = m_db.database();
    QSqlQuery pragmaQuery(db);
    if (!pragmaQuery.exec(QStringLiteral("PRAGMA table_info(search_history)"))) {
        return std::unexpected(
            QStringLiteral("Failed to inspect search_history schema: %1")
                .arg(pragmaQuery.lastError().text())
        );
    }

    bool hasMetadataId = false;
    while (pragmaQuery.next()) {
        if (pragmaQuery.value(1).toString() == QLatin1String("metadata_id")) {
            hasMetadataId = true;
            break;
        }
    }

    if (!hasMetadataId) {
        QSqlQuery alterQuery(db);
        if (!alterQuery.exec(QStringLiteral(
                "ALTER TABLE search_history ADD COLUMN metadata_id TEXT NOT NULL DEFAULT ''"
            ))) {
            return std::unexpected(
                QStringLiteral("Failed to add metadata_id column to search_history: %1")
                    .arg(alterQuery.lastError().text())
            );
        }
    }

    m_ensuredHistoryConnection = connName;
    return {};
}

std::expected<qint64, QString> LibraryRepository::addHistory(
    const QString& rawQuery,
    Category category,
    const QString& metadataId,
    int resultCount
) {
    if (auto schemaRes = ensureHistorySchema(); !schemaRes.has_value()) {
        return std::unexpected(schemaRes.error());
    }

    const QString trimmedQuery = rawQuery.trimmed();
    if (trimmedQuery.isEmpty()) {
        return std::unexpected(QStringLiteral("Search query cannot be empty"));
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral(R"SQL(
        INSERT INTO search_history (query, category, metadata_id, result_count, searched_at)
        VALUES (:query, :category, :metadata_id, :result_count, :searched_at)
    )SQL"));
    query.bindValue(QStringLiteral(":query"), nonNull(trimmedQuery));
    query.bindValue(QStringLiteral(":category"), nonNull(categoryToId(category)));
    query.bindValue(QStringLiteral(":metadata_id"), nonNull(metadataId.trimmed()));
    query.bindValue(QStringLiteral(":result_count"), resultCount < 0 ? 0 : resultCount);
    query.bindValue(
        QStringLiteral(":searched_at"),
        nonNull(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs))
    );

    if (!query.exec()) {
        return std::unexpected(
            QStringLiteral("Failed to insert search history: %1").arg(query.lastError().text())
        );
    }

    return query.lastInsertId().toLongLong();
}

QList<SearchHistoryEntry> LibraryRepository::listHistory(int limit) const {
    if (limit <= 0 || !ensureHistorySchema().has_value()) {
        return {};
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral(R"SQL(
        SELECT id, query, category, metadata_id, result_count, searched_at
        FROM search_history
        ORDER BY searched_at DESC, id DESC
        LIMIT :limit
    )SQL"));
    query.bindValue(QStringLiteral(":limit"), limit);

    if (!query.exec()) {
        return {};
    }

    QList<SearchHistoryEntry> entries;
    while (query.next()) {
        SearchHistoryEntry entry;
        entry.id = query.value(0).toLongLong();
        entry.rawQuery = query.value(1).toString();
        entry.category = categoryFromId(query.value(2).toString());
        entry.metadataId = query.value(3).toString();
        entry.resultCount = query.value(4).toInt();
        entry.searchedAt = parseIsoDateTime(query.value(5).toString());
        entries.append(std::move(entry));
    }
    return entries;
}

std::expected<void, QString> LibraryRepository::removeHistory(qint64 id) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("DELETE FROM search_history WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        return std::unexpected(
            QStringLiteral("Failed to remove search history entry: %1")
                .arg(query.lastError().text())
        );
    }
    return {};
}

std::expected<void, QString> LibraryRepository::clearHistory() {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    QSqlQuery query(m_db.database());
    if (!query.exec(QStringLiteral("DELETE FROM search_history"))) {
        return std::unexpected(
            QStringLiteral("Failed to clear search history: %1").arg(query.lastError().text())
        );
    }
    return {};
}

std::expected<void, QString> LibraryRepository::addFavorite(
    const TorrentResult& item,
    const QString& note
) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }
    if (item.id.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Favorite item id cannot be empty"));
    }

    const QString effectiveNote = note.isEmpty() ? item.favoriteNote : note;
    const QString uploadTimeIso = item.uploadTime.isValid()
        ? item.uploadTime.toUTC().toString(Qt::ISODateWithMs)
        : QString{};
    const QString savedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral(R"SQL(
        INSERT INTO favorites (
            id,
            provider_id,
            provider_name,
            title,
            detail_url,
            magnet_uri,
            torrent_download_url,
            info_hash,
            requires_auth_for_download,
            category,
            size_bytes,
            seeders,
            leechers,
            upload_time,
            version,
            video_quality,
            audio_quality,
            rating,
            imdb_id,
            tmdb_id,
            poster_url,
            overview,
            extra_tags,
            note,
            saved_at
        ) VALUES (
            :id,
            :provider_id,
            :provider_name,
            :title,
            :detail_url,
            :magnet_uri,
            :torrent_download_url,
            :info_hash,
            :requires_auth_for_download,
            :category,
            :size_bytes,
            :seeders,
            :leechers,
            :upload_time,
            :version,
            :video_quality,
            :audio_quality,
            :rating,
            :imdb_id,
            :tmdb_id,
            :poster_url,
            :overview,
            :extra_tags,
            :note,
            :saved_at
        )
        ON CONFLICT(id) DO UPDATE SET
            provider_id = excluded.provider_id,
            provider_name = excluded.provider_name,
            title = excluded.title,
            detail_url = excluded.detail_url,
            magnet_uri = excluded.magnet_uri,
            torrent_download_url = excluded.torrent_download_url,
            info_hash = excluded.info_hash,
            requires_auth_for_download = excluded.requires_auth_for_download,
            category = excluded.category,
            size_bytes = excluded.size_bytes,
            seeders = excluded.seeders,
            leechers = excluded.leechers,
            upload_time = excluded.upload_time,
            version = excluded.version,
            video_quality = excluded.video_quality,
            audio_quality = excluded.audio_quality,
            rating = excluded.rating,
            imdb_id = excluded.imdb_id,
            tmdb_id = excluded.tmdb_id,
            poster_url = excluded.poster_url,
            overview = excluded.overview,
            extra_tags = excluded.extra_tags,
            note = excluded.note,
            saved_at = excluded.saved_at
    )SQL"));

    query.bindValue(QStringLiteral(":id"), nonNull(item.id));
    query.bindValue(QStringLiteral(":provider_id"), nonNull(item.providerId));
    query.bindValue(QStringLiteral(":provider_name"), nonNull(item.providerName));
    query.bindValue(QStringLiteral(":title"), nonNull(item.title));
    query.bindValue(QStringLiteral(":detail_url"), nonNull(item.detailUrl));
    query.bindValue(QStringLiteral(":magnet_uri"), nonNull(item.magnetUri));
    query.bindValue(QStringLiteral(":torrent_download_url"), nonNull(item.torrentDownloadUrl));
    query.bindValue(QStringLiteral(":info_hash"), nonNull(item.infoHash));
    query.bindValue(
        QStringLiteral(":requires_auth_for_download"),
        item.requiresAuthForDownload ? 1 : 0
    );
    query.bindValue(QStringLiteral(":category"), nonNull(categoryToId(item.category)));
    query.bindValue(QStringLiteral(":size_bytes"), item.sizeBytes);
    query.bindValue(QStringLiteral(":seeders"), item.seeders);
    query.bindValue(QStringLiteral(":leechers"), item.leechers);
    query.bindValue(QStringLiteral(":upload_time"), nonNull(uploadTimeIso));
    query.bindValue(QStringLiteral(":version"), nonNull(item.version));
    query.bindValue(QStringLiteral(":video_quality"), nonNull(item.videoQuality));
    query.bindValue(QStringLiteral(":audio_quality"), nonNull(item.audioQuality));
    query.bindValue(QStringLiteral(":rating"), item.rating);
    query.bindValue(QStringLiteral(":imdb_id"), nonNull(item.imdbId));
    query.bindValue(QStringLiteral(":tmdb_id"), nonNull(item.tmdbId));
    query.bindValue(QStringLiteral(":poster_url"), nonNull(item.posterUrl));
    query.bindValue(QStringLiteral(":overview"), nonNull(item.overview));
    query.bindValue(QStringLiteral(":extra_tags"), nonNull(serializeTags(item.extraTags)));
    query.bindValue(QStringLiteral(":note"), nonNull(effectiveNote));
    query.bindValue(QStringLiteral(":saved_at"), nonNull(savedAtIso));

    if (!query.exec()) {
        return std::unexpected(
            QStringLiteral("Failed to save favorite: %1").arg(query.lastError().text())
        );
    }
    return {};
}

std::expected<void, QString> LibraryRepository::removeFavorite(const QString& resultId) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("DELETE FROM favorites WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), resultId);
    if (!query.exec()) {
        return std::unexpected(
            QStringLiteral("Failed to remove favorite: %1").arg(query.lastError().text())
        );
    }
    return {};
}

std::expected<void, QString> LibraryRepository::updateFavoriteNote(
    const QString& resultId,
    const QString& note
) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }
    if (resultId.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Favorite result id cannot be empty"));
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("UPDATE favorites SET note = :note WHERE id = :id"));
    query.bindValue(QStringLiteral(":note"), nonNull(note));
    query.bindValue(QStringLiteral(":id"), nonNull(resultId));
    if (!query.exec()) {
        return std::unexpected(
            QStringLiteral("Failed to update favorite note: %1").arg(query.lastError().text())
        );
    }
    if (query.numRowsAffected() == 0) {
        return std::unexpected(QStringLiteral("Favorite not found: %1").arg(resultId));
    }
    return {};
}

bool LibraryRepository::isFavorite(const QString& resultId) const {
    if (!m_db.isOpen() || resultId.trimmed().isEmpty()) {
        return false;
    }

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("SELECT 1 FROM favorites WHERE id = :id LIMIT 1"));
    query.bindValue(QStringLiteral(":id"), resultId);
    return query.exec() && query.next();
}

QList<TorrentResult> LibraryRepository::listFavorites() const {
    if (!m_db.isOpen()) {
        return {};
    }

    QSqlQuery query(m_db.database());
    if (!query.exec(QStringLiteral(R"SQL(
        SELECT
            id,
            provider_id,
            provider_name,
            title,
            detail_url,
            magnet_uri,
            torrent_download_url,
            info_hash,
            requires_auth_for_download,
            category,
            size_bytes,
            seeders,
            leechers,
            upload_time,
            version,
            video_quality,
            audio_quality,
            rating,
            imdb_id,
            tmdb_id,
            poster_url,
            overview,
            extra_tags,
            note,
            saved_at
        FROM favorites
        ORDER BY saved_at DESC, title ASC
    )SQL"))) {
        return {};
    }

    QList<TorrentResult> items;
    while (query.next()) {
        TorrentResult item;
        item.id = query.value(0).toString();
        item.providerId = query.value(1).toString();
        item.providerName = query.value(2).toString();
        item.title = query.value(3).toString();
        item.detailUrl = query.value(4).toString();
        item.magnetUri = query.value(5).toString();
        item.torrentDownloadUrl = query.value(6).toString();
        item.infoHash = query.value(7).toString();
        item.requiresAuthForDownload = query.value(8).toInt() != 0;
        item.category = categoryFromId(query.value(9).toString());
        item.sizeBytes = query.value(10).toLongLong();
        item.seeders = query.value(11).toInt();
        item.leechers = query.value(12).toInt();
        item.uploadTime = parseIsoDateTime(query.value(13).toString());
        item.version = query.value(14).toString();
        item.videoQuality = query.value(15).toString();
        item.audioQuality = query.value(16).toString();
        item.rating = query.value(17).toDouble();
        item.imdbId = query.value(18).toString();
        item.tmdbId = query.value(19).toString();
        item.posterUrl = query.value(20).toString();
        item.overview = query.value(21).toString();
        item.extraTags = deserializeTags(query.value(22).toString());
        item.favoriteNote = query.value(23).toString();
        item.savedAt = parseIsoDateTime(query.value(24).toString());
        items.append(std::move(item));
    }
    return items;
}

QSet<QString> LibraryRepository::favoriteIds() const {
    if (!m_db.isOpen()) {
        return {};
    }

    QSqlQuery query(m_db.database());
    if (!query.exec(QStringLiteral("SELECT id FROM favorites"))) {
        return {};
    }

    QSet<QString> ids;
    while (query.next()) {
        ids.insert(query.value(0).toString());
    }
    return ids;
}

} // namespace btsearcher

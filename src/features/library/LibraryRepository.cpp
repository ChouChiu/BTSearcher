// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/LibraryRepository.h"

#include <nlohmann/json.hpp>

#include <SQLiteCpp/Statement.h>
#include <cstdint>
#include <string>

namespace btsearcher {
namespace {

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
    nlohmann::json arr = nlohmann::json::array();
    for (const QString& tag : tags) {
        arr.push_back(tag.toStdString());
    }
    return QString::fromStdString(arr.dump());
}

QStringList deserializeTags(const QString& json) {
    if (json.isEmpty()) {
        return {};
    }
    const nlohmann::json parsed = nlohmann::json::parse(json.toStdString(), nullptr, false);
    if (parsed.is_discarded() || !parsed.is_array()) {
        return {};
    }
    QStringList tags;
    tags.reserve(static_cast<qsizetype>(parsed.size()));
    for (const auto& val : parsed) {
        if (val.is_string()) {
            tags.append(QString::fromStdString(val.get<std::string>()));
        }
    }
    return tags;
}

} // namespace

LibraryRepository::LibraryRepository(AppDatabase& db) : m_db(db) {}

std::expected<qint64, QString> LibraryRepository::addHistory(const QString& rawQuery, Category category,
                                                             const QString& metadataId, int resultCount) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    const QString trimmedQuery = rawQuery.trimmed();
    if (trimmedQuery.isEmpty()) {
        return std::unexpected(QStringLiteral("Search query cannot be empty"));
    }

    try {
        SQLite::Statement query(m_db.database(), R"SQL(
            INSERT INTO search_history (query, category, metadata_id, result_count, searched_at)
            VALUES (?, ?, ?, ?, ?)
        )SQL");
        query.bind(1, trimmedQuery.toStdString());
        query.bind(2, categoryToId(category).toStdString());
        query.bind(3, metadataId.trimmed().toStdString());
        query.bind(4, resultCount < 0 ? 0 : resultCount);
        query.bind(5, QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toStdString());
        query.exec();
        return static_cast<qint64>(m_db.database().getLastInsertRowid());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to insert search history: %1").arg(QString::fromUtf8(ex.what())));
    }
}

QList<SearchHistoryEntry> LibraryRepository::listHistory(int limit) const {
    if (limit <= 0 || !m_db.isOpen()) {
        return {};
    }

    try {
        SQLite::Statement query(m_db.database(), R"SQL(
            SELECT id, query, category, metadata_id, result_count, searched_at
            FROM search_history
            ORDER BY searched_at DESC, id DESC
            LIMIT ?
        )SQL");
        query.bind(1, limit);

        QList<SearchHistoryEntry> entries;
        while (query.executeStep()) {
            SearchHistoryEntry entry;
            entry.id = static_cast<qint64>(query.getColumn(0).getInt64());
            entry.rawQuery = QString::fromUtf8(query.getColumn(1).getString());
            entry.category = categoryFromId(QString::fromUtf8(query.getColumn(2).getString()));
            entry.metadataId = QString::fromUtf8(query.getColumn(3).getString());
            entry.resultCount = query.getColumn(4).getInt();
            entry.searchedAt = parseIsoDateTime(QString::fromUtf8(query.getColumn(5).getString()));
            entries.append(std::move(entry));
        }
        return entries;
    } catch (const std::exception&) {
        return {};
    }
}

std::expected<void, QString> LibraryRepository::removeHistory(qint64 id) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    try {
        SQLite::Statement query(m_db.database(), "DELETE FROM search_history WHERE id = ?");
        query.bind(1, static_cast<std::int64_t>(id));
        query.exec();
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(
            QStringLiteral("Failed to remove search history entry: %1").arg(QString::fromUtf8(ex.what())));
    }
}

std::expected<void, QString> LibraryRepository::clearHistory() {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    try {
        m_db.database().exec("DELETE FROM search_history");
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to clear search history: %1").arg(QString::fromUtf8(ex.what())));
    }
}

std::expected<void, QString> LibraryRepository::addFavorite(const TorrentResult& item, const QString& note) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }
    if (item.id.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Favorite item id cannot be empty"));
    }

    const QString effectiveNote = note.isEmpty() ? item.favoriteNote : note;
    const QString uploadTimeIso =
        item.uploadTime.isValid() ? item.uploadTime.toUTC().toString(Qt::ISODateWithMs) : QString{};
    const QString savedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    try {
        SQLite::Statement query(m_db.database(), R"SQL(
            INSERT INTO favorites (
                id, provider_id, provider_name, title, detail_url, magnet_uri,
                torrent_download_url, info_hash, category, size_bytes, seeders, leechers,
                upload_time, version, video_quality, audio_quality, rating,
                imdb_id, tmdb_id, poster_url, overview, extra_tags, note, saved_at
            ) VALUES (
                ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?
            )
            ON CONFLICT(id) DO UPDATE SET
                provider_id = excluded.provider_id,
                provider_name = excluded.provider_name,
                title = excluded.title,
                detail_url = excluded.detail_url,
                magnet_uri = excluded.magnet_uri,
                torrent_download_url = excluded.torrent_download_url,
                info_hash = excluded.info_hash,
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
        )SQL");

        query.bind(1, item.id.toStdString());
        query.bind(2, item.providerId.toStdString());
        query.bind(3, item.providerName.toStdString());
        query.bind(4, item.title.toStdString());
        query.bind(5, item.detailUrl.toStdString());
        query.bind(6, item.magnetUri.toStdString());
        query.bind(7, item.torrentDownloadUrl.toStdString());
        query.bind(8, item.infoHash.toStdString());
        query.bind(9, categoryToId(item.category).toStdString());
        query.bind(10, static_cast<std::int64_t>(item.sizeBytes));
        query.bind(11, item.seeders);
        query.bind(12, item.leechers);
        query.bind(13, uploadTimeIso.toStdString());
        query.bind(14, item.version.toStdString());
        query.bind(15, item.videoQuality.toStdString());
        query.bind(16, item.audioQuality.toStdString());
        query.bind(17, item.rating);
        query.bind(18, item.imdbId.toStdString());
        query.bind(19, item.tmdbId.toStdString());
        query.bind(20, item.posterUrl.toStdString());
        query.bind(21, item.overview.toStdString());
        query.bind(22, serializeTags(item.extraTags).toStdString());
        query.bind(23, effectiveNote.toStdString());
        query.bind(24, savedAtIso.toStdString());
        query.exec();
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to save favorite: %1").arg(QString::fromUtf8(ex.what())));
    }
}

std::expected<void, QString> LibraryRepository::removeFavorite(const QString& resultId) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    try {
        SQLite::Statement query(m_db.database(), "DELETE FROM favorites WHERE id = ?");
        query.bind(1, resultId.toStdString());
        query.exec();
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to remove favorite: %1").arg(QString::fromUtf8(ex.what())));
    }
}

std::expected<void, QString> LibraryRepository::updateFavoriteNote(const QString& resultId, const QString& note) {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }
    if (resultId.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Favorite result id cannot be empty"));
    }

    try {
        SQLite::Statement query(m_db.database(), "UPDATE favorites SET note = ? WHERE id = ?");
        query.bind(1, note.toStdString());
        query.bind(2, resultId.toStdString());
        const int affected = query.exec();
        if (affected == 0) {
            return std::unexpected(QStringLiteral("Favorite not found: %1").arg(resultId));
        }
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to update favorite note: %1").arg(QString::fromUtf8(ex.what())));
    }
}

bool LibraryRepository::isFavorite(const QString& resultId) const {
    if (!m_db.isOpen() || resultId.trimmed().isEmpty()) {
        return false;
    }

    try {
        SQLite::Statement query(m_db.database(), "SELECT 1 FROM favorites WHERE id = ? LIMIT 1");
        query.bind(1, resultId.toStdString());
        return query.executeStep();
    } catch (const std::exception&) {
        return false;
    }
}

QList<TorrentResult> LibraryRepository::listFavorites() const {
    if (!m_db.isOpen()) {
        return {};
    }

    try {
        SQLite::Statement query(m_db.database(), R"SQL(
            SELECT
                id, provider_id, provider_name, title, detail_url, magnet_uri,
                torrent_download_url, info_hash, category, size_bytes, seeders, leechers,
                upload_time, version, video_quality, audio_quality, rating,
                imdb_id, tmdb_id, poster_url, overview, extra_tags, note, saved_at
            FROM favorites
            ORDER BY saved_at DESC, title ASC
        )SQL");

        QList<TorrentResult> items;
        while (query.executeStep()) {
            TorrentResult item;
            item.id = QString::fromUtf8(query.getColumn(0).getString());
            item.providerId = QString::fromUtf8(query.getColumn(1).getString());
            item.providerName = QString::fromUtf8(query.getColumn(2).getString());
            item.title = QString::fromUtf8(query.getColumn(3).getString());
            item.detailUrl = QString::fromUtf8(query.getColumn(4).getString());
            item.magnetUri = QString::fromUtf8(query.getColumn(5).getString());
            item.torrentDownloadUrl = QString::fromUtf8(query.getColumn(6).getString());
            item.infoHash = QString::fromUtf8(query.getColumn(7).getString());
            item.category = categoryFromId(QString::fromUtf8(query.getColumn(8).getString()));
            item.sizeBytes = static_cast<qint64>(query.getColumn(9).getInt64());
            item.seeders = query.getColumn(10).getInt();
            item.leechers = query.getColumn(11).getInt();
            item.uploadTime = parseIsoDateTime(QString::fromUtf8(query.getColumn(12).getString()));
            item.version = QString::fromUtf8(query.getColumn(13).getString());
            item.videoQuality = QString::fromUtf8(query.getColumn(14).getString());
            item.audioQuality = QString::fromUtf8(query.getColumn(15).getString());
            item.rating = query.getColumn(16).getDouble();
            item.imdbId = QString::fromUtf8(query.getColumn(17).getString());
            item.tmdbId = QString::fromUtf8(query.getColumn(18).getString());
            item.posterUrl = QString::fromUtf8(query.getColumn(19).getString());
            item.overview = QString::fromUtf8(query.getColumn(20).getString());
            item.extraTags = deserializeTags(QString::fromUtf8(query.getColumn(21).getString()));
            item.favoriteNote = QString::fromUtf8(query.getColumn(22).getString());
            item.savedAt = parseIsoDateTime(QString::fromUtf8(query.getColumn(23).getString()));
            items.append(std::move(item));
        }
        return items;
    } catch (const std::exception&) {
        return {};
    }
}

QSet<QString> LibraryRepository::favoriteIds() const {
    if (!m_db.isOpen()) {
        return {};
    }

    try {
        SQLite::Statement query(m_db.database(), "SELECT id FROM favorites");
        QSet<QString> ids;
        while (query.executeStep()) {
            ids.insert(QString::fromUtf8(query.getColumn(0).getString()));
        }
        return ids;
    } catch (const std::exception&) {
        return {};
    }
}

} // namespace btsearcher

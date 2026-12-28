// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/storage/AppDatabase.h"

#include <QDir>
#include <QFileInfo>

#include <SQLiteCpp/Exception.h>
#include <array>
#include <utility>

namespace btsearcher {

AppDatabase::~AppDatabase() {
    close();
}

AppDatabase::AppDatabase(AppDatabase&& other) noexcept
    : m_db(std::move(other.m_db)), m_dbPath(std::exchange(other.m_dbPath, {})) {}

AppDatabase& AppDatabase::operator=(AppDatabase&& other) noexcept {
    if (this != &other) {
        close();
        m_db = std::move(other.m_db);
        m_dbPath = std::exchange(other.m_dbPath, {});
    }
    return *this;
}

std::expected<void, QString> AppDatabase::open(const QString& dbPath) {
    close();

    const QString trimmedPath = dbPath.trimmed();
    if (trimmedPath.isEmpty()) {
        return std::unexpected(QStringLiteral("Database path cannot be empty"));
    }

    if (trimmedPath != QLatin1String(":memory:")) {
        const QFileInfo info(trimmedPath);
        if (!info.dir().exists() && !QDir().mkpath(info.dir().absolutePath())) {
            return std::unexpected(
                QStringLiteral("Failed to create database directory: %1").arg(info.dir().absolutePath()));
        }
    }

    try {
        m_db =
            std::make_unique<SQLite::Database>(trimmedPath.toStdString(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        m_dbPath = trimmedPath;
    } catch (const std::exception& ex) {
        m_db.reset();
        m_dbPath.clear();
        return std::unexpected(QStringLiteral("Failed to open SQLite database: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (auto initResult = initializeSchema(); !initResult.has_value()) {
        close();
        return initResult;
    }

    return {};
}

void AppDatabase::close() {
    m_db.reset();
    m_dbPath.clear();
}

bool AppDatabase::isOpen() const noexcept {
    return m_db != nullptr;
}

SQLite::Database& AppDatabase::database() {
    return *m_db;
}

const SQLite::Database& AppDatabase::database() const {
    return *m_db;
}

QString AppDatabase::databasePath() const {
    return m_dbPath;
}

std::expected<void, QString> AppDatabase::initializeSchema() {
    if (!isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    try {
        m_db->exec("PRAGMA foreign_keys = ON;");
        if (m_dbPath != QLatin1String(":memory:")) {
            m_db->exec("PRAGMA journal_mode = WAL;");
        }

        static constexpr std::array<const char*, 6> kSchemaStatements = {
            R"SQL(
                CREATE TABLE IF NOT EXISTS search_history (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    query TEXT NOT NULL,
                    category TEXT NOT NULL DEFAULT 'all',
                    metadata_id TEXT NOT NULL DEFAULT '',
                    result_count INTEGER NOT NULL DEFAULT 0,
                    searched_at TEXT NOT NULL
                )
            )SQL",
            R"SQL(
                CREATE INDEX IF NOT EXISTS idx_search_history_searched_at
                    ON search_history(searched_at DESC)
            )SQL",
            R"SQL(
                CREATE TABLE IF NOT EXISTS favorites (
                    id TEXT PRIMARY KEY,
                    provider_id TEXT NOT NULL,
                    provider_name TEXT NOT NULL DEFAULT '',
                    title TEXT NOT NULL,
                    detail_url TEXT NOT NULL DEFAULT '',
                    magnet_uri TEXT NOT NULL DEFAULT '',
                    torrent_download_url TEXT NOT NULL DEFAULT '',
                    info_hash TEXT NOT NULL DEFAULT '',
                    category TEXT NOT NULL DEFAULT 'other',
                    size_bytes INTEGER NOT NULL DEFAULT -1,
                    seeders INTEGER NOT NULL DEFAULT -1,
                    leechers INTEGER NOT NULL DEFAULT -1,
                    upload_time TEXT NOT NULL DEFAULT '',
                    version TEXT NOT NULL DEFAULT '',
                    video_quality TEXT NOT NULL DEFAULT '',
                    audio_quality TEXT NOT NULL DEFAULT '',
                    rating REAL NOT NULL DEFAULT -1.0,
                    imdb_id TEXT NOT NULL DEFAULT '',
                    tmdb_id TEXT NOT NULL DEFAULT '',
                    poster_url TEXT NOT NULL DEFAULT '',
                    overview TEXT NOT NULL DEFAULT '',
                    extra_tags TEXT NOT NULL DEFAULT '[]',
                    note TEXT NOT NULL DEFAULT '',
                    saved_at TEXT NOT NULL
                )
            )SQL",
            R"SQL(
                CREATE INDEX IF NOT EXISTS idx_favorites_saved_at
                    ON favorites(saved_at DESC)
            )SQL",
            R"SQL(
                CREATE TABLE IF NOT EXISTS metadata_cache (
                    cache_key TEXT PRIMARY KEY,
                    id_type TEXT NOT NULL DEFAULT '',
                    id_value TEXT NOT NULL DEFAULT '',
                    payload_json TEXT NOT NULL,
                    updated_at TEXT NOT NULL,
                    expires_at TEXT NOT NULL DEFAULT ''
                )
            )SQL",
            R"SQL(
                CREATE TABLE IF NOT EXISTS app_state (
                    key TEXT PRIMARY KEY,
                    value TEXT NOT NULL,
                    updated_at TEXT NOT NULL
                )
            )SQL",
        };

        for (const char* sql : kSchemaStatements) {
            m_db->exec(sql);
        }
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to initialize schema: %1").arg(QString::fromUtf8(ex.what())));
    }

    return {};
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/storage/AppDatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>

#include <atomic>
#include <utility>

namespace btsearcher {
namespace {

std::atomic<quint64> g_connectionCounter{0};

std::expected<void, QString> execStatement(QSqlDatabase& db, const QString& sql) {
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        return std::unexpected(
            QStringLiteral("SQL failed: %1 (error: %2)").arg(sql, query.lastError().text())
        );
    }
    return {};
}

} // namespace

AppDatabase::~AppDatabase() {
    close();
}

AppDatabase::AppDatabase(AppDatabase&& other) noexcept
    : m_connectionName(std::exchange(other.m_connectionName, {}))
    , m_dbPath(std::exchange(other.m_dbPath, {})) {}

AppDatabase& AppDatabase::operator=(AppDatabase&& other) noexcept {
    if (this != &other) {
        close();
        m_connectionName = std::exchange(other.m_connectionName, {});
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
                QStringLiteral("Failed to create database directory: %1").arg(info.dir().absolutePath())
            );
        }
    }

    const quint64 id = g_connectionCounter.fetch_add(1, std::memory_order_relaxed) + 1;
    m_connectionName = QStringLiteral("btsearcher_db_%1").arg(id);
    m_dbPath = trimmedPath;

    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
        db.setDatabaseName(m_dbPath);
        if (!db.open()) {
            const QString err = db.lastError().text();
            db = QSqlDatabase();
            close();
            return std::unexpected(QStringLiteral("Failed to open SQLite database: %1").arg(err));
        }
    }

    if (auto initResult = initializeSchema(); !initResult.has_value()) {
        close();
        return initResult;
    }

    return {};
}

void AppDatabase::close() {
    if (m_connectionName.isEmpty()) {
        return;
    }

    const QString connName = std::exchange(m_connectionName, {});
    m_dbPath.clear();

    if (QSqlDatabase::contains(connName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(connName, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(connName);
    }
}

bool AppDatabase::isOpen() const {
    if (m_connectionName.isEmpty() || !QSqlDatabase::contains(m_connectionName)) {
        return false;
    }
    const QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    return db.isValid() && db.isOpen();
}

QSqlDatabase AppDatabase::database() const {
    if (m_connectionName.isEmpty()) {
        return {};
    }
    return QSqlDatabase::database(m_connectionName, false);
}

QString AppDatabase::connectionName() const {
    return m_connectionName;
}

QString AppDatabase::databasePath() const {
    return m_dbPath;
}

std::expected<void, QString> AppDatabase::initializeSchema() {
    QSqlDatabase db = database();
    if (!db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    if (auto r = execStatement(db, QStringLiteral("PRAGMA foreign_keys = ON;")); !r) {
        return r;
    }
    if (m_dbPath != QLatin1String(":memory:")) {
        if (auto r = execStatement(db, QStringLiteral("PRAGMA journal_mode = WAL;")); !r) {
            return r;
        }
    }

    static const QStringList kSchemaStatements = {
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS search_history (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                query TEXT NOT NULL,
                category TEXT NOT NULL DEFAULT 'all',
                result_count INTEGER NOT NULL DEFAULT 0,
                searched_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE INDEX IF NOT EXISTS idx_search_history_searched_at
                ON search_history(searched_at DESC)
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS favorites (
                id TEXT PRIMARY KEY,
                provider_id TEXT NOT NULL,
                provider_name TEXT NOT NULL DEFAULT '',
                title TEXT NOT NULL,
                detail_url TEXT NOT NULL DEFAULT '',
                magnet_uri TEXT NOT NULL DEFAULT '',
                torrent_download_url TEXT NOT NULL DEFAULT '',
                info_hash TEXT NOT NULL DEFAULT '',
                requires_auth_for_download INTEGER NOT NULL DEFAULT 0,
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
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE INDEX IF NOT EXISTS idx_favorites_saved_at
                ON favorites(saved_at DESC)
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS metadata_cache (
                cache_key TEXT PRIMARY KEY,
                id_type TEXT NOT NULL DEFAULT '',
                id_value TEXT NOT NULL DEFAULT '',
                payload_json TEXT NOT NULL,
                updated_at TEXT NOT NULL,
                expires_at TEXT NOT NULL DEFAULT ''
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS app_state (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL,
                updated_at TEXT NOT NULL
            )
        )SQL"),
    };

    for (const QString& sql : kSchemaStatements) {
        if (auto r = execStatement(db, sql); !r) {
            return r;
        }
    }
    return {};
}

} // namespace btsearcher

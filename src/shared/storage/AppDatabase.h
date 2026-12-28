// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>

#include <SQLiteCpp/Database.h>
#include <expected>
#include <memory>

namespace btsearcher {

class AppDatabase {
public:
    AppDatabase() = default;
    ~AppDatabase();

    AppDatabase(const AppDatabase&) = delete;
    AppDatabase& operator=(const AppDatabase&) = delete;
    AppDatabase(AppDatabase&& other) noexcept;
    AppDatabase& operator=(AppDatabase&& other) noexcept;

    [[nodiscard]] std::expected<void, QString> open(const QString& dbPath);
    void close();

    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] SQLite::Database& database();
    [[nodiscard]] const SQLite::Database& database() const;
    [[nodiscard]] QString databasePath() const;

private:
    [[nodiscard]] std::expected<void, QString> initializeSchema();

    std::unique_ptr<SQLite::Database> m_db;
    QString m_dbPath;
};

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QSqlDatabase>
#include <QString>

#include <expected>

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

    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] QSqlDatabase database() const;
    [[nodiscard]] QString connectionName() const;
    [[nodiscard]] QString databasePath() const;

private:
    [[nodiscard]] std::expected<void, QString> initializeSchema();

    QString m_connectionName;
    QString m_dbPath;
};

} // namespace btsearcher

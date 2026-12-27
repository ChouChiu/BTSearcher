// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>

#include <expected>

namespace btsearcher::sql_helpers {

inline QString nonNull(const QString& value) {
    return value.isNull() ? QStringLiteral("") : value;
}

inline std::expected<void, QString> execStatement(QSqlDatabase& db, const QString& sql) {
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        return std::unexpected(QStringLiteral("SQL failed: %1 (error: %2)").arg(sql, query.lastError().text()));
    }
    return {};
}

} // namespace btsearcher::sql_helpers

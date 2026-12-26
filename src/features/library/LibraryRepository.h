// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/TorrentResult.h"
#include "shared/storage/AppDatabase.h"

#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QSet>
#include <QString>
#include <QtTypes>

#include <expected>

namespace btsearcher {

struct SearchHistoryEntry {
    qint64 id = 0;
    QString rawQuery;
    Category category = Category::All;
    QString metadataId;
    int resultCount = 0;
    QDateTime searchedAt;

    bool operator==(const SearchHistoryEntry&) const = default;
};

class LibraryRepository {
public:
    explicit LibraryRepository(AppDatabase& db);

    [[nodiscard]] std::expected<qint64, QString> addHistory(
        const QString& rawQuery,
        Category category,
        const QString& metadataId,
        int resultCount
    );
    [[nodiscard]] QList<SearchHistoryEntry> listHistory(int limit = 100) const;
    [[nodiscard]] std::expected<void, QString> removeHistory(qint64 id);
    [[nodiscard]] std::expected<void, QString> clearHistory();

    [[nodiscard]] std::expected<void, QString> addFavorite(
        const TorrentResult& item,
        const QString& note = {}
    );
    [[nodiscard]] std::expected<void, QString> removeFavorite(const QString& resultId);
    [[nodiscard]] std::expected<void, QString> updateFavoriteNote(
        const QString& resultId,
        const QString& note
    );
    [[nodiscard]] bool isFavorite(const QString& resultId) const;
    [[nodiscard]] QList<TorrentResult> listFavorites() const;
    [[nodiscard]] QSet<QString> favoriteIds() const;

private:
    [[nodiscard]] std::expected<void, QString> ensureHistorySchema() const;

    AppDatabase& m_db;
    mutable QString m_ensuredHistoryConnection;
};

} // namespace btsearcher

Q_DECLARE_METATYPE(btsearcher::SearchHistoryEntry)

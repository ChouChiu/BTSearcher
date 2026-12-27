// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/TorrentResult.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

namespace btsearcher {

class TorrentTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColTitle = 0,
        ColSite,
        ColVersion,
        ColSize,
        ColSeeders,
        ColUploadTime,
        ColRating,
        ColVideoQuality,
        ColAudioQuality,
        ColCount
    };

    enum Role {
        SortRole = Qt::UserRole + 1,
        ResultRole,
        ProviderIdRole,
        SizeBytesRole,
        SeedersRole,
        RatingRole,
        VideoScoreRole,
        AudioScoreRole,
        CategoryRole,
        FavoriteRole,
        LeechersRole,
        ColumnSemanticRole,
        IsGroupRowRole
    };

    enum ColumnSemantic { SemanticDefault = 0, SemanticVideoQuality, SemanticAudioQuality, SemanticSeeders };

    explicit TorrentTableModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role = Qt::DisplayRole) const override;

    void clear();
    void appendResults(const QList<TorrentResult>& results);
    void updateResult(const TorrentResult& updated);

    void setDeduplicateResults(bool enabled) noexcept;
    [[nodiscard]] bool deduplicateResults() const noexcept;

    void setFavoriteIds(const QSet<QString>& favoriteIds);
    void setFavorite(const QString& id, bool fav);
    [[nodiscard]] bool isFavorite(const QString& id) const;

    [[nodiscard]] std::optional<TorrentResult> resultAt(int row) const;
    [[nodiscard]] const QList<TorrentResult>& allResults() const;

    void retranslateHeaders();

private:
    QList<TorrentResult> m_results;
    QSet<QString> m_favoriteIds;
    QHash<QString, int> m_hashToRow;
    QHash<QString, int> m_titleToRow;
    bool m_deduplicateResults = false;
};

} // namespace btsearcher

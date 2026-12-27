// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/search/TorrentProxyModel.h"
#include "shared/domain/TorrentResult.h"

#include <QAbstractItemModel>
#include <QDateTime>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

namespace btsearcher {

class SubtitleGroupTreeModel : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Column {
        ColGroupOrTitle = 0,
        ColEpisode,
        ColSite,
        ColSize,
        ColSeeders,
        ColVideoQuality,
        ColAudioQuality,
        ColUploadTime,
        ColCount
    };

    explicit SubtitleGroupTreeModel(QObject* parent = nullptr);

    void setSourceProxyModel(TorrentProxyModel* proxyModel);
    [[nodiscard]] TorrentProxyModel* sourceProxyModel() const noexcept;

    void setEpisodeSortOrder(Qt::SortOrder order);
    [[nodiscard]] Qt::SortOrder episodeSortOrder() const noexcept;

    void setDeduplicateByHash(bool enabled);
    [[nodiscard]] bool deduplicateByHash() const noexcept;

    void setFavoriteIds(const QSet<QString>& favoriteIds);
    void setFavorite(const QString& id, bool fav);
    [[nodiscard]] bool isFavorite(const QString& id) const;

    void rebuildNow();
    void retranslateHeaders();

    [[nodiscard]] bool isGroupIndex(const QModelIndex& index) const;
    [[nodiscard]] std::optional<TorrentResult> resultForIndex(const QModelIndex& index) const;
    [[nodiscard]] QList<TorrentResult> groupResults(const QModelIndex& groupIndex) const;
    [[nodiscard]] QString groupName(const QModelIndex& groupIndex) const;
    [[nodiscard]] int groupCount() const noexcept;

    [[nodiscard]] QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QModelIndex parent(const QModelIndex& child) const override;
    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role = Qt::DisplayRole) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;

private:
    enum class SubtitleScript { None = 0, Simplified, Traditional, Dual };

    struct ChildEntry {
        TorrentResult result;
        QStringList mergedProviders;
    };

    struct GroupNode {
        QString normalizedKey;
        QString displayName;
        SubtitleScript subtitleScript = SubtitleScript::None;
        bool isUncategorized = false;
        int distinctEpisodeCount = 0;
        qint64 totalSizeBytes = -1;
        int maxSeeders = -1;
        QString bestVideoQuality;
        int bestVideoScore = 0;
        QDateTime latestUploadTime;
        QStringList distinctSites;
        std::vector<ChildEntry> children;
    };

    void scheduleRebuild();
    void disconnectSource();

    QPointer<TorrentProxyModel> m_sourceProxy;
    Qt::SortOrder m_episodeSortOrder = Qt::AscendingOrder;
    bool m_deduplicateByHash = true;
    bool m_rebuildScheduled = false;
    QSet<QString> m_favoriteIds;
    std::vector<GroupNode> m_groups;
};

} // namespace btsearcher

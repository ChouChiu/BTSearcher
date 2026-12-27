// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/search/TorrentProxyModel.h"
#include "shared/domain/TorrentResult.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>

#include <vector>

namespace btsearcher {

enum class SubtitleScript { None = 0, Simplified, Traditional, Dual };

struct SubtitleGroupChild {
    TorrentResult result;
    QStringList mergedProviders;
};

struct SubtitleGroupNode {
    QString normalizedKey;
    QString displayName;
    SubtitleScript subtitleScript = SubtitleScript::None;
    bool isUncategorized = false;
    int distinctEpisodeCount = 0;
    qint64 totalSizeBytes = -1;
    int maxSeeders = -1;
    QString bestVideoQuality;
    int bestVideoScore = 0;
    int bestAudioScore = 0;
    double bestRating = -1.0;
    double bestRelevanceScore = 0.0;
    QString bestVersionSortKey;
    QDateTime latestUploadTime;
    QStringList distinctSites;
    std::vector<SubtitleGroupChild> children;
};

struct SubtitleGroupBuildOptions {
    Qt::SortOrder episodeOrder = Qt::AscendingOrder;
    TorrentProxyModel::SortField primaryField = TorrentProxyModel::SortField::Seeders;
    Qt::SortOrder primaryOrder = Qt::DescendingOrder;
    TorrentProxyModel::SortField secondaryField = TorrentProxyModel::SortField::UploadTime;
    Qt::SortOrder secondaryOrder = Qt::DescendingOrder;
    bool deduplicateByHash = true;
};

class SubtitleGroupBuilder {
public:
    [[nodiscard]] static std::vector<SubtitleGroupNode> build(const QList<TorrentResult>& items,
                                                              const SubtitleGroupBuildOptions& options);
};

} // namespace btsearcher

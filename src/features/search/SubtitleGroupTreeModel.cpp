// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SubtitleGroupTreeModel.h"

#include "features/search/TorrentTableModel.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <limits>

namespace btsearcher {
namespace {

constexpr quintptr kRootInternalId = std::numeric_limits<quintptr>::max();

QString siteDisplayText(const TorrentResult& item) {
    return localizedSiteDisplayName(item.providerId, item.providerName);
}

QString accessibleSeedersLeechers(int seeders, int leechers) {
    if (seeders < 0 && leechers < 0) {
        return SubtitleGroupTreeModel::tr("Unknown seeders and leechers");
    }
    const QString sPart = seeders >= 0 ? SubtitleGroupTreeModel::tr("%1 seeders").arg(seeders)
                                       : SubtitleGroupTreeModel::tr("unknown seeders");
    const QString lPart = leechers >= 0 ? SubtitleGroupTreeModel::tr("%1 leechers").arg(leechers)
                                        : SubtitleGroupTreeModel::tr("unknown leechers");
    return QStringLiteral("%1, %2").arg(sPart, lPart);
}

int columnSemanticFor(int column) noexcept {
    switch (column) {
    case SubtitleGroupTreeModel::ColVideoQuality:
        return static_cast<int>(TorrentTableModel::SemanticVideoQuality);
    case SubtitleGroupTreeModel::ColAudioQuality:
        return static_cast<int>(TorrentTableModel::SemanticAudioQuality);
    case SubtitleGroupTreeModel::ColSeeders:
        return static_cast<int>(TorrentTableModel::SemanticSeeders);
    default:
        return static_cast<int>(TorrentTableModel::SemanticDefault);
    }
}

} // namespace

SubtitleGroupTreeModel::SubtitleGroupTreeModel(QObject* parent) : QAbstractItemModel(parent) {}

void SubtitleGroupTreeModel::setSourceProxyModel(TorrentProxyModel* proxyModel) {
    if (m_sourceProxy == proxyModel) {
        return;
    }

    disconnectSource();
    m_sourceProxy = proxyModel;

    if (m_sourceProxy != nullptr) {
        connect(m_sourceProxy, &QAbstractItemModel::modelReset, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::layoutChanged, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::rowsInserted, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::rowsRemoved, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::dataChanged, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &TorrentProxyModel::primarySortChanged, this, &SubtitleGroupTreeModel::scheduleRebuild);
    }

    rebuildNow();
}

TorrentProxyModel* SubtitleGroupTreeModel::sourceProxyModel() const noexcept {
    return m_sourceProxy;
}

void SubtitleGroupTreeModel::setEpisodeSortOrder(Qt::SortOrder order) {
    if (m_episodeSortOrder == order) {
        return;
    }
    m_episodeSortOrder = order;
    rebuildNow();
}

Qt::SortOrder SubtitleGroupTreeModel::episodeSortOrder() const noexcept {
    return m_episodeSortOrder;
}

void SubtitleGroupTreeModel::setDeduplicateByHash(bool enabled) {
    if (m_deduplicateByHash == enabled) {
        return;
    }
    m_deduplicateByHash = enabled;
    rebuildNow();
}

bool SubtitleGroupTreeModel::deduplicateByHash() const noexcept {
    return m_deduplicateByHash;
}

void SubtitleGroupTreeModel::setFavoriteIds(const QSet<QString>& favoriteIds) {
    m_favoriteIds = favoriteIds;
    for (std::size_t g = 0; g < m_groups.size(); ++g) {
        const auto childCount = static_cast<int>(m_groups[g].children.size());
        if (childCount > 0) {
            const QModelIndex parentIdx = createIndex(static_cast<int>(g), 0, kRootInternalId);
            emit dataChanged(index(0, ColGroupOrTitle, parentIdx), index(childCount - 1, ColGroupOrTitle, parentIdx),
                             {Qt::DisplayRole, TorrentTableModel::FavoriteRole});
        }
    }
}

void SubtitleGroupTreeModel::setFavorite(const QString& id, bool fav) {
    if (id.isEmpty() || m_favoriteIds.contains(id) == fav) {
        return;
    }
    if (fav) {
        m_favoriteIds.insert(id);
    } else {
        m_favoriteIds.remove(id);
    }

    for (std::size_t g = 0; g < m_groups.size(); ++g) {
        const auto& children = m_groups[g].children;
        const QModelIndex parentIdx = createIndex(static_cast<int>(g), 0, kRootInternalId);
        for (std::size_t c = 0; c < children.size(); ++c) {
            if (children[c].result.id == id) {
                const QModelIndex childIdx = index(static_cast<int>(c), ColGroupOrTitle, parentIdx);
                emit dataChanged(childIdx, childIdx, {Qt::DisplayRole, TorrentTableModel::FavoriteRole});
            }
        }
    }
}

bool SubtitleGroupTreeModel::isFavorite(const QString& id) const {
    return !id.isEmpty() && m_favoriteIds.contains(id);
}

void SubtitleGroupTreeModel::disconnectSource() {
    if (m_sourceProxy != nullptr) {
        disconnect(m_sourceProxy, nullptr, this, nullptr);
    }
}

void SubtitleGroupTreeModel::scheduleRebuild() {
    if (m_rebuildScheduled) {
        return;
    }
    m_rebuildScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_rebuildScheduled) {
            rebuildNow();
        }
    });
}

void SubtitleGroupTreeModel::rebuildNow() {
    m_rebuildScheduled = false;

    beginResetModel();
    m_groups.clear();

    if (m_sourceProxy != nullptr) {
        const int rows = m_sourceProxy->rowCount();
        QList<TorrentResult> items;
        items.reserve(std::max(0, rows));
        for (int row = 0; row < rows; ++row) {
            const QVariant var = m_sourceProxy->data(m_sourceProxy->index(row, 0), TorrentTableModel::ResultRole);
            if (var.canConvert<TorrentResult>()) {
                items.append(var.value<TorrentResult>());
            }
        }

        const SubtitleGroupBuildOptions options{
            .episodeOrder = m_episodeSortOrder,
            .primaryField = m_sourceProxy->primarySortField(),
            .primaryOrder = m_sourceProxy->primarySortOrder(),
            .secondaryField = m_sourceProxy->secondarySortField(),
            .secondaryOrder = m_sourceProxy->secondarySortOrder(),
            .deduplicateByHash = m_deduplicateByHash,
        };
        m_groups = SubtitleGroupBuilder::build(items, options);
    }

    endResetModel();
}

void SubtitleGroupTreeModel::retranslateHeaders() {
    emit headerDataChanged(Qt::Horizontal, 0, ColCount - 1);
    if (!m_groups.empty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_groups.size()) - 1, ColCount - 1), {Qt::DisplayRole});
        for (std::size_t g = 0; g < m_groups.size(); ++g) {
            const auto childCount = static_cast<int>(m_groups[g].children.size());
            if (childCount > 0) {
                const QModelIndex parentIdx = createIndex(static_cast<int>(g), 0, kRootInternalId);
                emit dataChanged(index(0, ColSite, parentIdx), index(childCount - 1, ColSite, parentIdx),
                                 {Qt::DisplayRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
            }
        }
    }
}

bool SubtitleGroupTreeModel::isGroupIndex(const QModelIndex& index) const {
    return index.isValid() && index.internalId() == kRootInternalId && index.row() >= 0 &&
           static_cast<std::size_t>(index.row()) < m_groups.size();
}

std::optional<TorrentResult> SubtitleGroupTreeModel::resultForIndex(const QModelIndex& index) const {
    if (!index.isValid() || index.internalId() == kRootInternalId) {
        return std::nullopt;
    }
    const auto groupRow = static_cast<std::size_t>(index.internalId());
    if (groupRow >= m_groups.size()) {
        return std::nullopt;
    }
    const auto& children = m_groups[groupRow].children;
    if (index.row() < 0 || static_cast<std::size_t>(index.row()) >= children.size()) {
        return std::nullopt;
    }
    return children[static_cast<std::size_t>(index.row())].result;
}

QList<TorrentResult> SubtitleGroupTreeModel::groupResults(const QModelIndex& groupIndex) const {
    QList<TorrentResult> results;
    if (!isGroupIndex(groupIndex)) {
        return results;
    }
    const auto& children = m_groups[static_cast<std::size_t>(groupIndex.row())].children;
    results.reserve(static_cast<qsizetype>(children.size()));
    for (const SubtitleGroupChild& child : children) {
        results.append(child.result);
    }
    return results;
}

QString SubtitleGroupTreeModel::groupName(const QModelIndex& groupIndex) const {
    if (!isGroupIndex(groupIndex)) {
        return {};
    }
    const SubtitleGroupNode& group = m_groups[static_cast<std::size_t>(groupIndex.row())];
    if (group.isUncategorized) {
        return tr("Uncategorized");
    }
    switch (group.subtitleScript) {
    case SubtitleScript::Simplified:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Simplified"));
    case SubtitleScript::Traditional:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Traditional"));
    case SubtitleScript::Dual:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Dual"));
    case SubtitleScript::None:
        return group.displayName;
    }
    return group.displayName;
}

int SubtitleGroupTreeModel::groupCount() const noexcept {
    return static_cast<int>(m_groups.size());
}

QModelIndex SubtitleGroupTreeModel::index(int row, int column, const QModelIndex& parent) const {
    if (row < 0 || column < 0 || column >= ColCount) {
        return {};
    }
    if (!parent.isValid()) {
        if (static_cast<std::size_t>(row) >= m_groups.size()) {
            return {};
        }
        return createIndex(row, column, kRootInternalId);
    }
    if (parent.column() != 0 || parent.internalId() != kRootInternalId) {
        return {};
    }
    const auto groupRow = static_cast<std::size_t>(parent.row());
    if (groupRow >= m_groups.size() || static_cast<std::size_t>(row) >= m_groups[groupRow].children.size()) {
        return {};
    }
    return createIndex(row, column, static_cast<quintptr>(groupRow));
}

QModelIndex SubtitleGroupTreeModel::parent(const QModelIndex& child) const {
    if (!child.isValid() || child.internalId() == kRootInternalId) {
        return {};
    }
    const auto groupRow = static_cast<std::size_t>(child.internalId());
    if (groupRow >= m_groups.size()) {
        return {};
    }
    return createIndex(static_cast<int>(groupRow), 0, kRootInternalId);
}

int SubtitleGroupTreeModel::rowCount(const QModelIndex& parent) const {
    if (!parent.isValid()) {
        return static_cast<int>(m_groups.size());
    }
    if (parent.column() != 0 || parent.internalId() != kRootInternalId) {
        return 0;
    }
    const auto groupRow = static_cast<std::size_t>(parent.row());
    if (groupRow >= m_groups.size()) {
        return 0;
    }
    return static_cast<int>(m_groups[groupRow].children.size());
}

int SubtitleGroupTreeModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid() && parent.column() != 0) {
        return 0;
    }
    return ColCount;
}

QVariant SubtitleGroupTreeModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.column() < 0 || index.column() >= ColCount) {
        return {};
    }

    if (index.internalId() == kRootInternalId) {
        const auto groupRow = static_cast<std::size_t>(index.row());
        if (groupRow >= m_groups.size()) {
            return {};
        }
        const SubtitleGroupNode& group = m_groups[groupRow];

        switch (role) {
        case TorrentTableModel::VideoScoreRole:
            return group.bestVideoScore;
        case TorrentTableModel::AudioScoreRole:
            return 0;
        case TorrentTableModel::SeedersRole:
            return group.maxSeeders;
        case TorrentTableModel::LeechersRole:
            return -1;
        case TorrentTableModel::ColumnSemanticRole:
            return columnSemanticFor(index.column());
        case TorrentTableModel::IsGroupRowRole:
            return true;
        default:
            break;
        }

        if (role == Qt::DisplayRole) {
            switch (index.column()) {
            case ColGroupOrTitle:
                return QStringLiteral("%1 (%2)").arg(groupName(index)).arg(group.children.size());
            case ColEpisode:
                return group.distinctEpisodeCount > 0 ? tr("%n ep(s)", "", group.distinctEpisodeCount)
                                                      : tr("%n item(s)", "", static_cast<int>(group.children.size()));
            case ColSite:
                if (group.distinctSites.size() > 1) {
                    return tr("%n site(s)", "", static_cast<int>(group.distinctSites.size()));
                }
                return group.distinctSites.isEmpty() ? QString()
                                                     : localizedSiteDisplayName(QString(), group.distinctSites.first());
            case ColSize:
                return group.totalSizeBytes >= 0 ? formatSizeBytes(group.totalSizeBytes) : emDash();
            case ColSeeders:
                return group.maxSeeders >= 0 ? QString::number(group.maxSeeders) : emDash();
            case ColVideoQuality:
                return group.bestVideoQuality.isEmpty() ? emDash() : group.bestVideoQuality;
            case ColAudioQuality:
                return QString();
            case ColUploadTime:
                return group.latestUploadTime.isValid()
                           ? group.latestUploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                           : emDash();
            default:
                return {};
            }
        }

        if (role == Qt::AccessibleTextRole) {
            switch (index.column()) {
            case ColGroupOrTitle:
                return tr("Release group %1, %2")
                    .arg(groupName(index), tr("%n item(s)", "", static_cast<int>(group.children.size())));
            case ColEpisode:
                return group.distinctEpisodeCount > 0 ? tr("%n episode(s)", "", group.distinctEpisodeCount)
                                                      : tr("%n item(s)", "", static_cast<int>(group.children.size()));
            case ColSite:
                return group.distinctSites.isEmpty()
                           ? tr("Unknown site")
                           : localizedSiteNames(group.distinctSites).join(QStringLiteral(", "));
            case ColSize:
                return group.totalSizeBytes >= 0 ? formatSizeBytes(group.totalSizeBytes) : tr("Unknown size");
            case ColSeeders:
                return group.maxSeeders >= 0 ? tr("Up to %1 seeders").arg(group.maxSeeders) : tr("Unknown seeders");
            case ColVideoQuality:
                return group.bestVideoQuality.isEmpty() ? tr("Not available") : group.bestVideoQuality;
            case ColAudioQuality:
                return tr("Not available");
            case ColUploadTime:
                return group.latestUploadTime.isValid()
                           ? group.latestUploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                           : tr("Unknown upload time");
            default:
                return {};
            }
        }

        if (role == Qt::BackgroundRole) {
            return QBrush(groupRowBackgroundColor(QApplication::palette()));
        }
        if (role == Qt::FontRole && index.column() == ColGroupOrTitle) {
            QFont boldFont;
            boldFont.setBold(true);
            return boldFont;
        }
        if (role == Qt::TextAlignmentRole) {
            switch (index.column()) {
            case ColSize:
            case ColSeeders:
                return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
            case ColEpisode:
            case ColVideoQuality:
            case ColAudioQuality:
            case ColUploadTime:
                return static_cast<int>(Qt::AlignCenter);
            default:
                return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
            }
        }
        if (role == Qt::ForegroundRole) {
            const bool dark = isActivePaletteDark();
            switch (index.column()) {
            case ColEpisode:
            case ColSite:
            case ColUploadTime:
                return mutedTableTextColor(dark);
            case ColSize:
                return group.totalSizeBytes < 0 ? QVariant(mutedTableTextColor(dark)) : QVariant();
            case ColVideoQuality:
                return group.bestVideoQuality.isEmpty() ? QVariant(mutedTableTextColor(dark)) : QVariant();
            case ColSeeders:
                return seederStatusColor(group.maxSeeders, dark);
            default:
                return {};
            }
        }
        if (role == Qt::ToolTipRole) {
            if (index.column() == ColSite && !group.distinctSites.isEmpty()) {
                return localizedSiteNames(group.distinctSites).join(QStringLiteral(", "));
            }
            if (index.column() == ColSeeders && group.maxSeeders >= 0) {
                return tr("Max seeders: %1").arg(group.maxSeeders);
            }
            if (index.column() == ColUploadTime && group.latestUploadTime.isValid()) {
                return group.latestUploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
            }
        }
        return {};
    }

    const auto groupRow = static_cast<std::size_t>(index.internalId());
    if (groupRow >= m_groups.size()) {
        return {};
    }
    const auto& children = m_groups[groupRow].children;
    if (index.row() < 0 || static_cast<std::size_t>(index.row()) >= children.size()) {
        return {};
    }

    const SubtitleGroupChild& child = children[static_cast<std::size_t>(index.row())];
    const TorrentResult& item = child.result;
    const bool fav = !item.id.isEmpty() && m_favoriteIds.contains(item.id);

    switch (role) {
    case TorrentTableModel::ResultRole:
        return QVariant::fromValue(item);
    case TorrentTableModel::ProviderIdRole:
        return item.providerId;
    case TorrentTableModel::SizeBytesRole:
        return item.sizeBytes;
    case TorrentTableModel::SeedersRole:
        return item.seeders;
    case TorrentTableModel::LeechersRole:
        return item.leechers;
    case TorrentTableModel::RatingRole:
        return item.rating;
    case TorrentTableModel::VideoScoreRole:
        return item.videoQualityScore;
    case TorrentTableModel::AudioScoreRole:
        return item.audioQualityScore;
    case TorrentTableModel::CategoryRole:
        return QVariant::fromValue(item.category);
    case TorrentTableModel::FavoriteRole:
        return fav;
    case TorrentTableModel::ColumnSemanticRole:
        return columnSemanticFor(index.column());
    case TorrentTableModel::IsGroupRowRole:
        return false;
    default:
        break;
    }

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColGroupOrTitle: {
            QString display = fav ? (QStringLiteral("\u2605 ") + item.title) : item.title;
            if (item.isDirectDownload && !display.contains(QLatin1String("[Direct]"), Qt::CaseInsensitive)) {
                display += QStringLiteral(" [Direct]");
            }
            return display;
        }
        case ColEpisode:
            return item.episodeLabel.isEmpty() ? emDash() : item.episodeLabel;
        case ColSite: {
            QString primarySite = siteDisplayText(item);
            if (child.mergedProviders.size() > 1) {
                return QStringLiteral("%1 (+%2)").arg(primarySite).arg(child.mergedProviders.size() - 1);
            }
            return primarySite;
        }
        case ColSize:
            return item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : emDash();
        case ColSeeders:
            return formatSeedersLeechers(item.seeders, item.leechers);
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? emDash() : item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? emDash() : item.audioQuality;
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                                             : emDash();
        default:
            return {};
        }
    }

    if (role == Qt::AccessibleTextRole) {
        switch (index.column()) {
        case ColGroupOrTitle: {
            QString speech = fav ? tr("Favorited: %1").arg(item.title) : item.title;
            if (item.isDirectDownload) {
                speech += tr(", direct download");
            }
            return speech;
        }
        case ColEpisode:
            return item.episodeLabel.isEmpty() ? tr("Not available") : item.episodeLabel;
        case ColSite:
            return child.mergedProviders.size() > 1
                       ? tr("Available on %1").arg(localizedSiteNames(child.mergedProviders).join(QStringLiteral(", ")))
                       : siteDisplayText(item);
        case ColSize:
            return item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : tr("Unknown size");
        case ColSeeders:
            return accessibleSeedersLeechers(item.seeders, item.leechers);
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? tr("Not available") : item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? tr("Not available") : item.audioQuality;
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                                             : tr("Unknown upload time");
        default:
            return {};
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColSize:
        case ColSeeders:
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        case ColEpisode:
        case ColVideoQuality:
        case ColAudioQuality:
        case ColUploadTime:
            return static_cast<int>(Qt::AlignCenter);
        default:
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    if (role == Qt::ForegroundRole) {
        const bool dark = isActivePaletteDark();
        switch (index.column()) {
        case ColSite:
        case ColUploadTime:
            return mutedTableTextColor(dark);
        case ColEpisode:
            return item.episodeLabel.isEmpty() ? QVariant(mutedTableTextColor(dark)) : QVariant();
        case ColSize:
            return item.sizeBytes < 0 ? QVariant(mutedTableTextColor(dark)) : QVariant();
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? QVariant(mutedTableTextColor(dark)) : QVariant();
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? QVariant(mutedTableTextColor(dark)) : QVariant();
        case ColSeeders:
            return seederStatusColor(item.seeders, dark);
        default:
            break;
        }
    }

    if (role == Qt::ToolTipRole) {
        switch (index.column()) {
        case ColGroupOrTitle:
            return item.title;
        case ColSite:
            return child.mergedProviders.size() > 1
                       ? tr("Available on: %1")
                             .arg(localizedSiteNames(child.mergedProviders).join(QStringLiteral(", ")))
                       : siteDisplayText(item);
        case ColSeeders:
            if (item.seeders >= 0 || item.leechers >= 0) {
                const QString sText = item.seeders >= 0 ? QString::number(item.seeders) : emDash();
                const QString lText = item.leechers >= 0 ? QString::number(item.leechers) : emDash();
                return tr("Seeders: %1 / Leechers: %2").arg(sText, lText);
            }
            break;
        case ColUploadTime:
            if (item.uploadTime.isValid()) {
                return item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
            }
            break;
        case ColVideoQuality:
            return item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality;
        default:
            break;
        }
    }

    return {};
}

QVariant SubtitleGroupTreeModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractItemModel::headerData(section, orientation, role);
    }

    switch (section) {
    case ColGroupOrTitle:
        return tr("Group / Title");
    case ColEpisode:
        return tr("Episode");
    case ColSite:
        return tr("Site");
    case ColSize:
        return tr("Size");
    case ColSeeders:
        return tr("Seeders");
    case ColVideoQuality:
        return tr("Video Quality");
    case ColAudioQuality:
        return tr("Audio Quality");
    case ColUploadTime:
        return tr("Upload Time");
    default:
        return {};
    }
}

Qt::ItemFlags SubtitleGroupTreeModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

} // namespace btsearcher

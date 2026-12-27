// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentTableModel.h"

#include "shared/ui/UiThemeHelpers.h"

#include <QColor>
#include <QVariant>

namespace btsearcher {
namespace {

QString siteDisplayText(const TorrentResult& item) {
    QString primary = localizedSiteDisplayName(item.providerId, item.providerName);
    if (item.mergedProviders.size() > 1) {
        return QStringLiteral("%1 (+%2)").arg(primary).arg(item.mergedProviders.size() - 1);
    }
    return primary;
}

QString accessibleSeedersLeechers(int seeders, int leechers) {
    if (seeders < 0 && leechers < 0) {
        return TorrentTableModel::tr("Unknown seeders and leechers");
    }
    const QString sPart =
        seeders >= 0 ? TorrentTableModel::tr("%1 seeders").arg(seeders) : TorrentTableModel::tr("unknown seeders");
    const QString lPart =
        leechers >= 0 ? TorrentTableModel::tr("%1 leechers").arg(leechers) : TorrentTableModel::tr("unknown leechers");
    return QStringLiteral("%1, %2").arg(sPart, lPart);
}

bool isMissingCell(const TorrentResult& item, int column) {
    switch (column) {
    case TorrentTableModel::ColVersion:
        return item.version.isEmpty();
    case TorrentTableModel::ColSize:
        return item.sizeBytes < 0;
    case TorrentTableModel::ColSeeders:
        return item.seeders < 0 && item.leechers < 0;
    case TorrentTableModel::ColUploadTime:
        return !item.uploadTime.isValid();
    case TorrentTableModel::ColRating:
        return item.rating < 0.0;
    case TorrentTableModel::ColVideoQuality:
        return item.videoQuality.isEmpty();
    case TorrentTableModel::ColAudioQuality:
        return item.audioQuality.isEmpty();
    default:
        return false;
    }
}

} // namespace

TorrentTableModel::TorrentTableModel(QObject* parent) : QAbstractTableModel(parent) {}

int TorrentTableModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_results.size());
}

int TorrentTableModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return ColCount;
}

QVariant TorrentTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_results.size() || index.column() < 0 ||
        index.column() >= ColCount) {
        return {};
    }

    const TorrentResult& item = m_results.at(index.row());
    const bool fav = !item.id.isEmpty() && m_favoriteIds.contains(item.id);

    switch (role) {
    case ResultRole:
        return QVariant::fromValue(item);
    case ProviderIdRole:
        return item.providerId;
    case SizeBytesRole:
        return item.sizeBytes;
    case SeedersRole:
        return item.seeders;
    case LeechersRole:
        return item.leechers;
    case RatingRole:
        return item.rating;
    case VideoScoreRole:
        return item.videoQualityScore;
    case AudioScoreRole:
        return item.audioQualityScore;
    case CategoryRole:
        return QVariant::fromValue(item.category);
    case FavoriteRole:
        return fav;
    case IsGroupRowRole:
        return false;
    case ColumnSemanticRole:
        switch (index.column()) {
        case ColVideoQuality:
            return static_cast<int>(SemanticVideoQuality);
        case ColAudioQuality:
            return static_cast<int>(SemanticAudioQuality);
        case ColSeeders:
            return static_cast<int>(SemanticSeeders);
        default:
            return static_cast<int>(SemanticDefault);
        }
    default:
        break;
    }

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTitle: {
            QString display = fav ? (QStringLiteral("\u2605 ") + item.title) : item.title;
            if (item.isDirectDownload && !display.contains(QLatin1String("[Direct]"), Qt::CaseInsensitive)) {
                display += QStringLiteral(" [Direct]");
            }
            return display;
        }
        case ColSite:
            return siteDisplayText(item);
        case ColVersion:
            return item.version.isEmpty() ? emDash() : item.version;
        case ColSize:
            return item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : emDash();
        case ColSeeders:
            return formatSeedersLeechers(item.seeders, item.leechers);
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                                             : emDash();
        case ColRating:
            return item.rating >= 0.0 ? QStringLiteral("\u2605 %1").arg(QString::number(item.rating, 'f', 1))
                                      : emDash();
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? emDash() : item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? emDash() : item.audioQuality;
        default:
            return {};
        }
    }

    if (role == SortRole) {
        switch (index.column()) {
        case ColTitle:
            return item.title.toLower();
        case ColSite:
            return siteDisplayText(item).toLower();
        case ColVersion:
            return !item.versionSortKey.isEmpty() ? item.versionSortKey : item.version.toLower();
        case ColSize:
            return item.sizeBytes;
        case ColSeeders:
            return item.seeders;
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toMSecsSinceEpoch() : static_cast<qint64>(-1);
        case ColRating:
            return item.rating;
        case ColVideoQuality:
            return item.videoQualityScore;
        case ColAudioQuality:
            return item.audioQualityScore;
        default:
            return {};
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColSize:
        case ColSeeders:
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        case ColUploadTime:
        case ColRating:
        case ColVideoQuality:
        case ColAudioQuality:
            return static_cast<int>(Qt::AlignCenter);
        default:
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    if (role == Qt::AccessibleTextRole) {
        switch (index.column()) {
        case ColTitle: {
            QString speech = fav ? tr("Favorited: %1").arg(item.title) : item.title;
            if (item.isDirectDownload) {
                speech += tr(", direct download");
            }
            return speech;
        }
        case ColSite:
            if (item.mergedProviders.size() > 1) {
                return tr("Available on %1").arg(localizedSiteNames(item.mergedProviders).join(QStringLiteral(", ")));
            }
            return siteDisplayText(item);
        case ColVersion:
            return item.version.isEmpty() ? tr("Not available") : item.version;
        case ColSize:
            return item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : tr("Unknown size");
        case ColSeeders:
            return accessibleSeedersLeechers(item.seeders, item.leechers);
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                                             : tr("Unknown upload time");
        case ColRating:
            return item.rating >= 0.0 ? tr("Rating %1").arg(QString::number(item.rating, 'f', 1)) : tr("Unrated");
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? tr("Not available") : item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? tr("Not available") : item.audioQuality;
        default:
            return {};
        }
    }

    if (role == Qt::ForegroundRole) {
        const bool darkPalette = isActivePaletteDark();
        if (isMissingCell(item, index.column())) {
            return mutedTableTextColor(darkPalette);
        }

        switch (index.column()) {
        case ColSite:
        case ColVersion:
        case ColUploadTime:
            return mutedTableTextColor(darkPalette);
        case ColSeeders:
            return seederStatusColor(item.seeders, darkPalette);
        case ColRating:
            if (item.rating >= 0.0) {
                return ratingAccentColor(darkPalette);
            }
            break;
        default:
            break;
        }
    }

    if (role == Qt::ToolTipRole) {
        switch (index.column()) {
        case ColTitle:
            return item.title;
        case ColSite:
            if (item.mergedProviders.size() > 1) {
                return tr("Available on: %1").arg(localizedSiteNames(item.mergedProviders).join(QStringLiteral(", ")));
            }
            return localizedSiteDisplayName(item.providerId, item.providerName);
        case ColVersion:
            return item.version;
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

QVariant TorrentTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    switch (section) {
    case ColTitle:
        return tr("Title");
    case ColSite:
        return tr("Site");
    case ColVersion:
        return tr("Version");
    case ColSize:
        return tr("Size");
    case ColSeeders:
        return tr("Seeders");
    case ColUploadTime:
        return tr("Upload Time");
    case ColRating:
        return tr("Rating");
    case ColVideoQuality:
        return tr("Video");
    case ColAudioQuality:
        return tr("Audio");
    default:
        return {};
    }
}

void TorrentTableModel::clear() {
    if (m_results.isEmpty()) {
        m_hashToRow.clear();
        m_titleToRow.clear();
        return;
    }
    beginResetModel();
    m_results.clear();
    m_hashToRow.clear();
    m_titleToRow.clear();
    endResetModel();
}

void TorrentTableModel::setDeduplicateResults(bool enabled) noexcept {
    m_deduplicateResults = enabled;
}

bool TorrentTableModel::deduplicateResults() const noexcept {
    return m_deduplicateResults;
}

void TorrentTableModel::appendResults(const QList<TorrentResult>& results) {
    if (results.isEmpty()) {
        return;
    }

    if (!m_deduplicateResults) {
        const int first = static_cast<int>(m_results.size());
        const int last = first + static_cast<int>(results.size()) - 1;
        beginInsertRows(QModelIndex(), first, last);
        m_results.append(results);
        endInsertRows();
        return;
    }

    QList<TorrentResult> toInsert;
    toInsert.reserve(results.size());

    auto findExistingRow = [this](const QString& normHash, const QString& normTitle) -> int {
        if (!normHash.isEmpty()) {
            if (const auto it = m_hashToRow.constFind(normHash); it != m_hashToRow.constEnd()) {
                return it.value();
            }
        }
        if (!normTitle.isEmpty()) {
            if (const auto titleIt = m_titleToRow.constFind(normTitle); titleIt != m_titleToRow.constEnd()) {
                return titleIt.value();
            }
        }
        return -1;
    };

    for (const TorrentResult& incomingRaw : results) {
        TorrentResult incoming = incomingRaw;
        if (!incoming.infoHash.trimmed().isEmpty()) {
            incoming.infoHash = normalizeInfoHash(incoming.infoHash);
        }
        const QString normHash = incoming.infoHash;
        const QString normTitle = normalizeTitleForDedup(incoming.title);

        if (const int existingRow = findExistingRow(normHash, normTitle); existingRow >= 0) {
            mergeTorrentResultDuplicate(m_results[existingRow], incoming);
            if (!normHash.isEmpty()) {
                m_hashToRow.insert(normHash, existingRow);
            }
            const QString mergedHash = normalizeInfoHash(m_results[existingRow].infoHash);
            if (!mergedHash.isEmpty()) {
                m_hashToRow.insert(mergedHash, existingRow);
            }
            if (!normTitle.isEmpty() && !m_titleToRow.contains(normTitle)) {
                m_titleToRow.insert(normTitle, existingRow);
            }
            emit dataChanged(index(existingRow, 0), index(existingRow, ColCount - 1));
            continue;
        }

        bool mergedInBatch = false;
        for (TorrentResult& pending : toInsert) {
            const QString pendingHash = normalizeInfoHash(pending.infoHash);
            const QString pendingTitle = normalizeTitleForDedup(pending.title);
            const bool hashMatch = !normHash.isEmpty() && !pendingHash.isEmpty() && normHash == pendingHash;
            const bool titleMatch = !normTitle.isEmpty() && normTitle == pendingTitle;
            if (hashMatch || titleMatch) {
                mergeTorrentResultDuplicate(pending, incoming);
                mergedInBatch = true;
                break;
            }
        }
        if (!mergedInBatch) {
            toInsert.append(std::move(incoming));
        }
    }

    if (toInsert.isEmpty()) {
        return;
    }

    const int first = static_cast<int>(m_results.size());
    const int last = first + static_cast<int>(toInsert.size()) - 1;
    beginInsertRows(QModelIndex(), first, last);
    for (int i = 0; i < toInsert.size(); ++i) {
        const int row = first + i;
        const QString normHash = normalizeInfoHash(toInsert[i].infoHash);
        const QString normTitle = normalizeTitleForDedup(toInsert[i].title);
        if (!normHash.isEmpty()) {
            m_hashToRow.insert(normHash, row);
        }
        if (!normTitle.isEmpty() && !m_titleToRow.contains(normTitle)) {
            m_titleToRow.insert(normTitle, row);
        }
        m_results.append(std::move(toInsert[i]));
    }
    endInsertRows();
}

void TorrentTableModel::updateResult(const TorrentResult& updated) {
    for (int row = 0; row < m_results.size(); ++row) {
        const TorrentResult& existing = m_results.at(row);
        const bool sameId = !updated.id.isEmpty() && existing.id == updated.id;
        const bool sameDetail = updated.id.isEmpty() && existing.providerId == updated.providerId &&
                                !updated.detailUrl.isEmpty() && existing.detailUrl == updated.detailUrl;
        if (sameId || sameDetail) {
            m_results[row] = updated;
            emit dataChanged(index(row, 0), index(row, ColCount - 1));
            return;
        }
    }
}

void TorrentTableModel::setFavoriteIds(const QSet<QString>& favoriteIds) {
    m_favoriteIds = favoriteIds;
    if (!m_results.isEmpty()) {
        emit dataChanged(index(0, ColTitle), index(static_cast<int>(m_results.size()) - 1, ColTitle),
                         {Qt::DisplayRole, FavoriteRole});
    }
}

void TorrentTableModel::setFavorite(const QString& id, bool fav) {
    if (id.isEmpty()) {
        return;
    }
    const bool alreadyFav = m_favoriteIds.contains(id);
    if (alreadyFav == fav) {
        return;
    }

    if (fav) {
        m_favoriteIds.insert(id);
    } else {
        m_favoriteIds.remove(id);
    }

    for (int row = 0; row < m_results.size(); ++row) {
        if (m_results.at(row).id == id) {
            const QModelIndex idx = index(row, ColTitle);
            emit dataChanged(idx, idx, {Qt::DisplayRole, FavoriteRole});
        }
    }
}

bool TorrentTableModel::isFavorite(const QString& id) const {
    return !id.isEmpty() && m_favoriteIds.contains(id);
}

std::optional<TorrentResult> TorrentTableModel::resultAt(int row) const {
    if (row < 0 || row >= m_results.size()) {
        return std::nullopt;
    }
    return m_results.at(row);
}

const QList<TorrentResult>& TorrentTableModel::allResults() const {
    return m_results;
}

void TorrentTableModel::retranslateHeaders() {
    emit headerDataChanged(Qt::Horizontal, 0, ColCount - 1);
    if (!m_results.isEmpty()) {
        emit dataChanged(index(0, ColSite), index(static_cast<int>(m_results.size()) - 1, ColSite),
                         {Qt::DisplayRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
    }
}

} // namespace btsearcher

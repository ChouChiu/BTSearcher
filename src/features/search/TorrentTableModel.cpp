// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentTableModel.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QVariant>

namespace btsearcher {
namespace {

bool isActivePaletteDark() {
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

QColor mutedTableTextColor() {
    const QPalette pal = QApplication::palette();
    const QColor fg = pal.color(QPalette::Text);
    const QColor bg = pal.color(QPalette::Base);
    constexpr double kWeight = 0.58;
    return QColor::fromRgbF(static_cast<float>(fg.redF() * kWeight + bg.redF() * (1.0 - kWeight)),
                            static_cast<float>(fg.greenF() * kWeight + bg.greenF() * (1.0 - kWeight)),
                            static_cast<float>(fg.blueF() * kWeight + bg.blueF() * (1.0 - kWeight)));
}

QString emDash() {
    return QStringLiteral("\u2014");
}

QString formatSeedersLeechers(int seeders, int leechers) {
    if (seeders < 0 && leechers < 0) {
        return emDash();
    }
    const QString sText = seeders >= 0 ? QString::number(seeders) : emDash();
    const QString lText = leechers >= 0 ? QString::number(leechers) : emDash();
    return QStringLiteral("%1 / %2").arg(sText, lText);
}

QString siteDisplayText(const TorrentResult& item) {
    return !item.providerName.isEmpty() ? item.providerName : item.providerId;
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

    if (role == Qt::ForegroundRole) {
        if (isMissingCell(item, index.column())) {
            return mutedTableTextColor();
        }

        const bool darkPalette = isActivePaletteDark();
        switch (index.column()) {
        case ColSite:
        case ColVersion:
        case ColUploadTime:
            return mutedTableTextColor();
        case ColSeeders:
            if (item.seeders >= 20) {
                return darkPalette ? QColor(QStringLiteral("#4ade80")) : QColor(QStringLiteral("#15803d"));
            }
            if (item.seeders > 0) {
                return darkPalette ? QColor(QStringLiteral("#fbbf24")) : QColor(QStringLiteral("#b45309"));
            }
            return darkPalette ? QColor(QStringLiteral("#f87171")) : QColor(QStringLiteral("#b91c1c"));
        case ColRating:
            if (item.rating >= 0.0) {
                return darkPalette ? QColor(QStringLiteral("#fbbf24")) : QColor(QStringLiteral("#b45309"));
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
        return;
    }
    beginResetModel();
    m_results.clear();
    endResetModel();
}

void TorrentTableModel::appendResults(const QList<TorrentResult>& results) {
    if (results.isEmpty()) {
        return;
    }
    const int first = static_cast<int>(m_results.size());
    const int last = first + static_cast<int>(results.size()) - 1;
    beginInsertRows(QModelIndex(), first, last);
    m_results.append(results);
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
}

} // namespace btsearcher

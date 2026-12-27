// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentProxyModel.h"

#include "features/search/TorrentSortComparator.h"
#include "features/search/TorrentTableModel.h"

#include <QStringView>

#include <algorithm>

namespace btsearcher {
namespace {

bool matchesKeywordTokens(const TorrentResult& item, const QString& keyword) {
    const QString trimmed = keyword.trimmed();
    if (trimmed.isEmpty()) {
        return true;
    }

    qsizetype pos = 0;
    const qsizetype len = trimmed.size();
    while (pos < len) {
        while (pos < len && trimmed.at(pos).isSpace()) {
            ++pos;
        }
        if (pos >= len) {
            break;
        }
        const qsizetype start = pos;
        while (pos < len && !trimmed.at(pos).isSpace()) {
            ++pos;
        }
        const QStringView token(trimmed.constData() + start, pos - start);
        const bool matched =
            item.title.contains(token, Qt::CaseInsensitive) || item.providerName.contains(token, Qt::CaseInsensitive) ||
            item.providerId.contains(token, Qt::CaseInsensitive) || item.version.contains(token, Qt::CaseInsensitive) ||
            item.videoQuality.contains(token, Qt::CaseInsensitive) ||
            item.audioQuality.contains(token, Qt::CaseInsensitive) ||
            item.imdbId.contains(token, Qt::CaseInsensitive) || item.tmdbId.contains(token, Qt::CaseInsensitive) ||
            item.bangumiId.contains(token, Qt::CaseInsensitive) || item.infoHash.contains(token, Qt::CaseInsensitive) ||
            std::ranges::any_of(item.extraTags,
                                [&token](const QString& tag) { return tag.contains(token, Qt::CaseInsensitive); });
        if (!matched) {
            return false;
        }
    }
    return true;
}

} // namespace

TorrentProxyModel::TorrentProxyModel(QObject* parent) : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void TorrentProxyModel::setPrimarySort(SortField field, Qt::SortOrder order) {
    m_primaryField = field;
    m_primaryOrder = order;
    applySorting();
}

void TorrentProxyModel::setSecondarySort(SortField field, Qt::SortOrder order) {
    m_secondaryField = field;
    m_secondaryOrder = order;
    applySorting();
}

TorrentProxyModel::SortField TorrentProxyModel::primarySortField() const noexcept {
    return m_primaryField;
}

Qt::SortOrder TorrentProxyModel::primarySortOrder() const noexcept {
    return m_primaryOrder;
}

TorrentProxyModel::SortField TorrentProxyModel::secondarySortField() const noexcept {
    return m_secondaryField;
}

Qt::SortOrder TorrentProxyModel::secondarySortOrder() const noexcept {
    return m_secondaryOrder;
}

void TorrentProxyModel::sort(int column, Qt::SortOrder order) {
    if (column < 0) {
        QSortFilterProxyModel::sort(column, order);
        return;
    }

    const SortField mappedField = columnToSortField(column);
    const bool changed = (m_primaryField != mappedField) || (m_primaryOrder != order);
    m_primaryField = mappedField;
    m_primaryOrder = order;

    QSortFilterProxyModel::sort(column, order);

    if (changed) {
        emit primarySortChanged(m_primaryField, m_primaryOrder);
    }
}

void TorrentProxyModel::setFilterCriteria(const FilterCriteria& criteria) {
    if (m_criteria == criteria) {
        return;
    }
    beginFilterChange();
    m_criteria = criteria;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

const TorrentProxyModel::FilterCriteria& TorrentProxyModel::filterCriteria() const noexcept {
    return m_criteria;
}

void TorrentProxyModel::resetFilters() {
    setFilterCriteria(FilterCriteria{});
}

TorrentProxyModel::SortField TorrentProxyModel::columnToSortField(int column) noexcept {
    switch (column) {
    case TorrentTableModel::ColTitle:
        return SortField::Title;
    case TorrentTableModel::ColSite:
        return SortField::Site;
    case TorrentTableModel::ColVersion:
        return SortField::Version;
    case TorrentTableModel::ColSize:
        return SortField::Size;
    case TorrentTableModel::ColSeeders:
        return SortField::Seeders;
    case TorrentTableModel::ColUploadTime:
        return SortField::UploadTime;
    case TorrentTableModel::ColRating:
        return SortField::Rating;
    case TorrentTableModel::ColVideoQuality:
        return SortField::VideoQuality;
    case TorrentTableModel::ColAudioQuality:
        return SortField::AudioQuality;
    default:
        return SortField::Relevance;
    }
}

int TorrentProxyModel::sortFieldToColumn(SortField field) noexcept {
    switch (field) {
    case SortField::Title:
        return TorrentTableModel::ColTitle;
    case SortField::Site:
        return TorrentTableModel::ColSite;
    case SortField::Version:
        return TorrentTableModel::ColVersion;
    case SortField::Size:
        return TorrentTableModel::ColSize;
    case SortField::Seeders:
        return TorrentTableModel::ColSeeders;
    case SortField::UploadTime:
        return TorrentTableModel::ColUploadTime;
    case SortField::Rating:
        return TorrentTableModel::ColRating;
    case SortField::VideoQuality:
        return TorrentTableModel::ColVideoQuality;
    case SortField::AudioQuality:
        return TorrentTableModel::ColAudioQuality;
    case SortField::Relevance:
        return TorrentTableModel::ColTitle;
    }
    return TorrentTableModel::ColTitle;
}

void TorrentProxyModel::applySorting() {
    const int targetCol = std::max(0, sortFieldToColumn(m_primaryField));
    if (sortColumn() == targetCol && sortOrder() == m_primaryOrder) {
        invalidate();
    } else {
        QSortFilterProxyModel::sort(targetCol, m_primaryOrder);
    }
}

bool TorrentProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    const QAbstractItemModel* model = sourceModel();
    if (model == nullptr) {
        return true;
    }

    const QModelIndex idx = model->index(sourceRow, 0, sourceParent);
    const QVariant var = model->data(idx, TorrentTableModel::ResultRole);
    if (!var.canConvert<TorrentResult>()) {
        return true;
    }

    const auto item = var.value<TorrentResult>();

    if (!matchesKeywordTokens(item, m_criteria.keyword)) {
        return false;
    }
    if (m_criteria.minSeeders > 0 && item.seeders < m_criteria.minSeeders) {
        return false;
    }
    if (m_criteria.minSizeBytes >= 0 && (item.sizeBytes < 0 || item.sizeBytes < m_criteria.minSizeBytes)) {
        return false;
    }
    if (m_criteria.maxSizeBytes >= 0 && (item.sizeBytes < 0 || item.sizeBytes > m_criteria.maxSizeBytes)) {
        return false;
    }
    if (m_criteria.minVideoQualityScore > 0 && item.videoQualityScore < m_criteria.minVideoQualityScore) {
        return false;
    }
    if (m_criteria.minAudioQualityScore > 0 && item.audioQualityScore < m_criteria.minAudioQualityScore) {
        return false;
    }
    if (!m_criteria.allowedProviders.isEmpty()) {
        bool providerMatched = m_criteria.allowedProviders.contains(item.providerId);
        if (!providerMatched) {
            for (const QString& mergedId : item.mergedProviderIds) {
                if (m_criteria.allowedProviders.contains(mergedId)) {
                    providerMatched = true;
                    break;
                }
            }
        }
        if (!providerMatched) {
            return false;
        }
    }
    if (m_criteria.category != Category::All && item.category != m_criteria.category) {
        return false;
    }
    if (m_criteria.ratedOnly && item.rating < 0.0) {
        return false;
    }

    return true;
}

bool TorrentProxyModel::lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const {
    const QAbstractItemModel* model = sourceModel();
    if (model == nullptr) {
        return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
    }

    const QVariant leftVar =
        model->data(model->index(sourceLeft.row(), 0, sourceLeft.parent()), TorrentTableModel::ResultRole);
    const QVariant rightVar =
        model->data(model->index(sourceRight.row(), 0, sourceRight.parent()), TorrentTableModel::ResultRole);
    if (!leftVar.canConvert<TorrentResult>() || !rightVar.canConvert<TorrentResult>()) {
        return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
    }

    const auto leftItem = leftVar.value<TorrentResult>();
    const auto rightItem = rightVar.value<TorrentResult>();

    if (sortOrder() == Qt::DescendingOrder) {
        return shouldTorrentAppearBefore(rightItem, leftItem, m_primaryField, m_primaryOrder, m_secondaryField,
                                         m_secondaryOrder);
    }
    return shouldTorrentAppearBefore(leftItem, rightItem, m_primaryField, m_primaryOrder, m_secondaryField,
                                     m_secondaryOrder);
}

} // namespace btsearcher

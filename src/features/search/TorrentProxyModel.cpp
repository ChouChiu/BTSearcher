// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentProxyModel.h"

#include "features/search/TorrentTableModel.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace btsearcher {
namespace {

template <typename CompareFn>
int compareOptionalValues(
    bool lhsValid,
    bool rhsValid,
    Qt::SortOrder order,
    CompareFn&& compareFn
) {
    if (!lhsValid && !rhsValid) {
        return 0;
    }
    // Missing/unknown values ALWAYS sort LAST in both ascending and descending order.
    if (lhsValid && !rhsValid) {
        return -1;
    }
    if (!lhsValid && rhsValid) {
        return 1;
    }

    const int cmp = compareFn();
    return (order == Qt::AscendingOrder) ? cmp : -cmp;
}

int compareInt64(qint64 a, qint64 b) noexcept {
    if (a < b) {
        return -1;
    }
    if (a > b) {
        return 1;
    }
    return 0;
}

int compareDouble(double a, double b) noexcept {
    constexpr double kEps = 1e-9;
    if (std::abs(a - b) <= kEps) {
        return 0;
    }
    return (a < b) ? -1 : 1;
}

QString effectiveSiteName(const TorrentResult& item) {
    return !item.providerName.isEmpty() ? item.providerName : item.providerId;
}

QString effectiveVersionKey(const TorrentResult& item) {
    if (!item.versionSortKey.isEmpty()) {
        return item.versionSortKey;
    }
    return item.version.trimmed().toLower();
}

bool matchesKeywordTokens(const TorrentResult& item, const QString& keyword) {
    const QString trimmed = keyword.trimmed();
    if (trimmed.isEmpty()) {
        return true;
    }

    static const QRegularExpression kSpaceRe(QStringLiteral(R"(\s+)"));
    const QStringList tokens = trimmed.split(kSpaceRe, Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        const bool matched = item.title.contains(token, Qt::CaseInsensitive)
            || item.providerName.contains(token, Qt::CaseInsensitive)
            || item.providerId.contains(token, Qt::CaseInsensitive)
            || item.version.contains(token, Qt::CaseInsensitive)
            || item.videoQuality.contains(token, Qt::CaseInsensitive)
            || item.audioQuality.contains(token, Qt::CaseInsensitive)
            || item.imdbId.contains(token, Qt::CaseInsensitive)
            || item.tmdbId.contains(token, Qt::CaseInsensitive)
            || item.infoHash.contains(token, Qt::CaseInsensitive)
            || std::any_of(
                item.extraTags.cbegin(),
                item.extraTags.cend(),
                [&token](const QString& tag) {
                    return tag.contains(token, Qt::CaseInsensitive);
                }
            );
        if (!matched) {
            return false;
        }
    }
    return true;
}

} // namespace

TorrentProxyModel::TorrentProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent) {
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
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
    m_criteria = criteria;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_criteria = criteria;
    invalidateFilter();
#endif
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

bool TorrentProxyModel::filterAcceptsRow(
    int sourceRow,
    const QModelIndex& sourceParent
) const {
    const QAbstractItemModel* model = sourceModel();
    if (model == nullptr) {
        return true;
    }

    const QModelIndex idx = model->index(sourceRow, 0, sourceParent);
    const QVariant var = model->data(idx, TorrentTableModel::ResultRole);
    if (!var.canConvert<TorrentResult>()) {
        return true;
    }

    const TorrentResult item = var.value<TorrentResult>();

    if (!matchesKeywordTokens(item, m_criteria.keyword)) {
        return false;
    }
    if (m_criteria.minSeeders > 0 && item.seeders < m_criteria.minSeeders) {
        return false;
    }
    if (m_criteria.minSizeBytes >= 0
        && (item.sizeBytes < 0 || item.sizeBytes < m_criteria.minSizeBytes)) {
        return false;
    }
    if (m_criteria.maxSizeBytes >= 0
        && (item.sizeBytes < 0 || item.sizeBytes > m_criteria.maxSizeBytes)) {
        return false;
    }
    if (m_criteria.minVideoQualityScore > 0
        && item.videoQualityScore < m_criteria.minVideoQualityScore) {
        return false;
    }
    if (m_criteria.minAudioQualityScore > 0
        && item.audioQualityScore < m_criteria.minAudioQualityScore) {
        return false;
    }
    if (!m_criteria.allowedProviders.isEmpty()
        && !m_criteria.allowedProviders.contains(item.providerId)) {
        return false;
    }
    if (m_criteria.category != Category::All && item.category != m_criteria.category) {
        return false;
    }
    if (m_criteria.ratedOnly && item.rating < 0.0) {
        return false;
    }

    return true;
}

bool TorrentProxyModel::lessThan(
    const QModelIndex& sourceLeft,
    const QModelIndex& sourceRight
) const {
    const QAbstractItemModel* model = sourceModel();
    if (model == nullptr) {
        return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
    }

    const QVariant leftVar = model->data(
        model->index(sourceLeft.row(), 0, sourceLeft.parent()),
        TorrentTableModel::ResultRole
    );
    const QVariant rightVar = model->data(
        model->index(sourceRight.row(), 0, sourceRight.parent()),
        TorrentTableModel::ResultRole
    );
    if (!leftVar.canConvert<TorrentResult>() || !rightVar.canConvert<TorrentResult>()) {
        return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
    }

    const TorrentResult leftItem = leftVar.value<TorrentResult>();
    const TorrentResult rightItem = rightVar.value<TorrentResult>();

    // QSortFilterProxyModel invokes lessThan(right, left) when sortOrder() == DescendingOrder.
    // Swapping back here guarantees our composite primary/secondary/tertiary ordering AND our
    // "missing values always sort last" invariant hold identically in both directions.
    if (sortOrder() == Qt::DescendingOrder) {
        return shouldAppearBefore(rightItem, leftItem);
    }
    return shouldAppearBefore(leftItem, rightItem);
}

bool TorrentProxyModel::shouldAppearBefore(
    const TorrentResult& lhs,
    const TorrentResult& rhs
) const {
    int cmp = compareField(m_primaryField, m_primaryOrder, lhs, rhs);
    if (cmp != 0) {
        return cmp < 0;
    }

    if (m_secondaryField != m_primaryField) {
        cmp = compareField(m_secondaryField, m_secondaryOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    // Tertiary tiebreaker: Seeders DESC.
    if (m_primaryField != SortField::Seeders && m_secondaryField != SortField::Seeders) {
        cmp = compareField(SortField::Seeders, Qt::DescendingOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    // Deterministic quaternary tiebreaker: Title ASC.
    if (m_primaryField != SortField::Title && m_secondaryField != SortField::Title) {
        cmp = compareField(SortField::Title, Qt::AscendingOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    return false;
}

int TorrentProxyModel::compareField(
    SortField field,
    Qt::SortOrder order,
    const TorrentResult& lhs,
    const TorrentResult& rhs
) {
    switch (field) {
    case SortField::Relevance:
        return compareOptionalValues(
            true,
            true,
            order,
            [&lhs, &rhs]() { return compareDouble(lhs.relevanceScore, rhs.relevanceScore); }
        );

    case SortField::Title:
        return compareOptionalValues(
            !lhs.title.isEmpty(),
            !rhs.title.isEmpty(),
            order,
            [&lhs, &rhs]() {
                const int cmp = QString::compare(lhs.title, rhs.title, Qt::CaseInsensitive);
                return (cmp < 0) ? -1 : ((cmp > 0) ? 1 : 0);
            }
        );

    case SortField::Site: {
        const QString lhsSite = effectiveSiteName(lhs);
        const QString rhsSite = effectiveSiteName(rhs);
        return compareOptionalValues(
            !lhsSite.isEmpty(),
            !rhsSite.isEmpty(),
            order,
            [&lhsSite, &rhsSite]() {
                const int cmp = QString::compare(lhsSite, rhsSite, Qt::CaseInsensitive);
                return (cmp < 0) ? -1 : ((cmp > 0) ? 1 : 0);
            }
        );
    }

    case SortField::Version: {
        const QString lhsKey = effectiveVersionKey(lhs);
        const QString rhsKey = effectiveVersionKey(rhs);
        return compareOptionalValues(
            !lhsKey.isEmpty(),
            !rhsKey.isEmpty(),
            order,
            [&lhsKey, &rhsKey]() {
                const int cmp = QString::compare(lhsKey, rhsKey, Qt::CaseInsensitive);
                return (cmp < 0) ? -1 : ((cmp > 0) ? 1 : 0);
            }
        );
    }

    case SortField::Size:
        return compareOptionalValues(
            lhs.sizeBytes >= 0,
            rhs.sizeBytes >= 0,
            order,
            [&lhs, &rhs]() { return compareInt64(lhs.sizeBytes, rhs.sizeBytes); }
        );

    case SortField::Seeders:
        return compareOptionalValues(
            lhs.seeders >= 0,
            rhs.seeders >= 0,
            order,
            [&lhs, &rhs]() { return compareInt64(lhs.seeders, rhs.seeders); }
        );

    case SortField::UploadTime:
        return compareOptionalValues(
            lhs.uploadTime.isValid(),
            rhs.uploadTime.isValid(),
            order,
            [&lhs, &rhs]() {
                return compareInt64(
                    lhs.uploadTime.toMSecsSinceEpoch(),
                    rhs.uploadTime.toMSecsSinceEpoch()
                );
            }
        );

    case SortField::Rating:
        return compareOptionalValues(
            lhs.rating >= 0.0,
            rhs.rating >= 0.0,
            order,
            [&lhs, &rhs]() { return compareDouble(lhs.rating, rhs.rating); }
        );

    case SortField::VideoQuality:
        return compareOptionalValues(
            lhs.videoQualityScore > 0,
            rhs.videoQualityScore > 0,
            order,
            [&lhs, &rhs]() {
                return compareInt64(lhs.videoQualityScore, rhs.videoQualityScore);
            }
        );

    case SortField::AudioQuality:
        return compareOptionalValues(
            lhs.audioQualityScore > 0,
            rhs.audioQualityScore > 0,
            order,
            [&lhs, &rhs]() {
                return compareInt64(lhs.audioQualityScore, rhs.audioQualityScore);
            }
        );
    }

    return 0;
}

} // namespace btsearcher

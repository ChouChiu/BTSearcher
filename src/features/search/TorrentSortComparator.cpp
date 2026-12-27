// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentSortComparator.h"

#include <cmath>

namespace btsearcher {

int compareInt64(qint64 lhs, qint64 rhs) noexcept {
    if (lhs < rhs) {
        return -1;
    }
    if (lhs > rhs) {
        return 1;
    }
    return 0;
}

int compareDouble(double lhs, double rhs, double eps) noexcept {
    if (std::abs(lhs - rhs) <= eps) {
        return 0;
    }
    return (lhs < rhs) ? -1 : 1;
}

int compareStringCI(const QString& lhs, const QString& rhs) noexcept {
    const int cmp = QString::compare(lhs, rhs, Qt::CaseInsensitive);
    if (cmp < 0) {
        return -1;
    }
    return (cmp > 0) ? 1 : 0;
}

QString effectiveSiteName(const TorrentResult& item) {
    return !item.providerName.isEmpty() ? item.providerName : item.providerId;
}

QString effectiveVersionSortKey(const TorrentResult& item) {
    if (!item.versionSortKey.isEmpty()) {
        return item.versionSortKey;
    }
    return item.version.trimmed().toLower();
}

int compareTorrentResultField(TorrentSortField field, Qt::SortOrder order, const TorrentResult& lhs,
                              const TorrentResult& rhs) {
    switch (field) {
    case TorrentSortField::Relevance:
        return compareOptionalValues(
            true, true, order, [&lhs, &rhs]() { return compareDouble(lhs.relevanceScore, rhs.relevanceScore, 1e-9); });

    case TorrentSortField::Title:
        return compareOptionalValues(!lhs.title.isEmpty(), !rhs.title.isEmpty(), order,
                                     [&lhs, &rhs]() { return compareStringCI(lhs.title, rhs.title); });

    case TorrentSortField::Site: {
        const QString lhsSite = effectiveSiteName(lhs);
        const QString rhsSite = effectiveSiteName(rhs);
        return compareOptionalValues(!lhsSite.isEmpty(), !rhsSite.isEmpty(), order,
                                     [&lhsSite, &rhsSite]() { return compareStringCI(lhsSite, rhsSite); });
    }

    case TorrentSortField::Version: {
        const QString lhsKey = effectiveVersionSortKey(lhs);
        const QString rhsKey = effectiveVersionSortKey(rhs);
        return compareOptionalValues(!lhsKey.isEmpty(), !rhsKey.isEmpty(), order,
                                     [&lhsKey, &rhsKey]() { return compareStringCI(lhsKey, rhsKey); });
    }

    case TorrentSortField::Size:
        return compareOptionalValues(lhs.sizeBytes >= 0, rhs.sizeBytes >= 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.sizeBytes, rhs.sizeBytes); });

    case TorrentSortField::Seeders:
        return compareOptionalValues(lhs.seeders >= 0, rhs.seeders >= 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.seeders, rhs.seeders); });

    case TorrentSortField::UploadTime:
        return compareOptionalValues(lhs.uploadTime.isValid(), rhs.uploadTime.isValid(), order, [&lhs, &rhs]() {
            return compareInt64(lhs.uploadTime.toMSecsSinceEpoch(), rhs.uploadTime.toMSecsSinceEpoch());
        });

    case TorrentSortField::Rating:
        return compareOptionalValues(lhs.rating >= 0.0, rhs.rating >= 0.0, order,
                                     [&lhs, &rhs]() { return compareDouble(lhs.rating, rhs.rating, 1e-9); });

    case TorrentSortField::VideoQuality:
        return compareOptionalValues(lhs.videoQualityScore > 0, rhs.videoQualityScore > 0, order, [&lhs, &rhs]() {
            return compareInt64(lhs.videoQualityScore, rhs.videoQualityScore);
        });

    case TorrentSortField::AudioQuality:
        return compareOptionalValues(lhs.audioQualityScore > 0, rhs.audioQualityScore > 0, order, [&lhs, &rhs]() {
            return compareInt64(lhs.audioQualityScore, rhs.audioQualityScore);
        });
    }

    return 0;
}

bool shouldTorrentAppearBefore(const TorrentResult& lhs, const TorrentResult& rhs, TorrentSortField primaryField,
                               Qt::SortOrder primaryOrder, TorrentSortField secondaryField,
                               Qt::SortOrder secondaryOrder) {
    int cmp = compareTorrentResultField(primaryField, primaryOrder, lhs, rhs);
    if (cmp != 0) {
        return cmp < 0;
    }

    if (secondaryField != primaryField) {
        cmp = compareTorrentResultField(secondaryField, secondaryOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    if (primaryField != TorrentSortField::Seeders && secondaryField != TorrentSortField::Seeders) {
        cmp = compareTorrentResultField(TorrentSortField::Seeders, Qt::DescendingOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    if (primaryField != TorrentSortField::Title && secondaryField != TorrentSortField::Title) {
        cmp = compareTorrentResultField(TorrentSortField::Title, Qt::AscendingOrder, lhs, rhs);
        if (cmp != 0) {
            return cmp < 0;
        }
    }

    return false;
}

} // namespace btsearcher

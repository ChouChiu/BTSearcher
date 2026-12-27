// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/TorrentResult.h"

#include <QString>
#include <Qt>
#include <QtTypes>

namespace btsearcher {

enum class TorrentSortField {
    Relevance,
    Title,
    Site,
    Version,
    Size,
    Seeders,
    UploadTime,
    Rating,
    VideoQuality,
    AudioQuality,
};

template <typename CompareFn>
[[nodiscard]] int compareOptionalValues(bool lhsValid, bool rhsValid, Qt::SortOrder order, CompareFn&& compareFn) {
    if (!lhsValid && !rhsValid) {
        return 0;
    }
    if (lhsValid && !rhsValid) {
        return -1;
    }
    if (!lhsValid && rhsValid) {
        return 1;
    }
    const int cmp = compareFn();
    return (order == Qt::AscendingOrder) ? cmp : -cmp;
}

[[nodiscard]] int compareInt64(qint64 lhs, qint64 rhs) noexcept;
[[nodiscard]] int compareDouble(double lhs, double rhs, double eps = 1e-6) noexcept;
[[nodiscard]] int compareStringCI(const QString& lhs, const QString& rhs) noexcept;
[[nodiscard]] QString effectiveSiteName(const TorrentResult& item);
[[nodiscard]] QString effectiveVersionSortKey(const TorrentResult& item);

[[nodiscard]] int compareTorrentResultField(TorrentSortField field, Qt::SortOrder order, const TorrentResult& lhs,
                                            const TorrentResult& rhs);

[[nodiscard]] bool shouldTorrentAppearBefore(const TorrentResult& lhs, const TorrentResult& rhs,
                                             TorrentSortField primaryField, Qt::SortOrder primaryOrder,
                                             TorrentSortField secondaryField, Qt::SortOrder secondaryOrder);

} // namespace btsearcher

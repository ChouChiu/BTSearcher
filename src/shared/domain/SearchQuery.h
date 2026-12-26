// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace btsearcher {

struct SearchQuery {
    QString rawQuery;
    QString effectiveQuery;
    Category category = Category::All;
    QStringList enabledProviderIds;
    std::optional<MetadataInfo> metadata;
    int maxResultsPerProvider = 50;

    [[nodiscard]] QString queryText() const {
        return !effectiveQuery.isEmpty() ? effectiveQuery : rawQuery;
    }

    bool operator==(const SearchQuery&) const = default;
};

} // namespace btsearcher

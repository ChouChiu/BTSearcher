// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/metadata/MetadataIdParser.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/storage/AppDatabase.h"

#include <QString>

#include <optional>

namespace btsearcher {

class MetadataCache {
public:
    static constexpr int kDefaultTtlDays = 7;

    explicit MetadataCache(AppDatabase& db);

    [[nodiscard]] static QString idTypeToString(MetadataIdType type);
    [[nodiscard]] static MetadataIdType idTypeFromString(const QString& value);
    [[nodiscard]] static QString makeCacheKey(const ParsedMetadataId& id);

    [[nodiscard]] std::optional<MetadataInfo> load(const QString& key) const;
    bool save(const QString& key, const MetadataInfo& info, int ttlDays = kDefaultTtlDays);
    bool clear();

private:
    AppDatabase& m_db;
};

} // namespace btsearcher

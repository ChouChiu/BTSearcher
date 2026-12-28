// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"

#include <QString>

namespace btsearcher {

struct ParsedMetadataId {
    MetadataIdType type = MetadataIdType::None;
    QString normalizedId;
    QString rawMatch;
    MetadataMediaKind mediaKindHint = MetadataMediaKind::Unknown;

    [[nodiscard]] bool isValid() const noexcept { return type != MetadataIdType::None && !normalizedId.isEmpty(); }

    bool operator==(const ParsedMetadataId&) const = default;
};

class MetadataIdParser {
public:
    [[nodiscard]] static ParsedMetadataId parse(const QString& input, Category categoryHint = Category::All);
    [[nodiscard]] static QString badgeText(MetadataIdType type);
    [[nodiscard]] static bool isValidIsbn10(const QString& normalizedIsbn);
    [[nodiscard]] static bool isValidIsbn13(const QString& normalizedIsbn);
};

} // namespace btsearcher

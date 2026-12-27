// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/metadata/ReleaseMetadataParser.h"

#include <QString>

namespace btsearcher::detail {

[[nodiscard]] VideoQualityInfo parseVideoQuality(const QString& title);
[[nodiscard]] AudioQualityInfo parseAudioQuality(const QString& title);

} // namespace btsearcher::detail

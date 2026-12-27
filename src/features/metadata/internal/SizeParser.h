// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>
#include <QtTypes>

namespace btsearcher::detail {

[[nodiscard]] qint64 parseSizeToBytes(const QString& sizeText);

} // namespace btsearcher::detail

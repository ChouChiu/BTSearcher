// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace btsearcher::detail {

struct VersionExtractResult {
    QString version;
    QStringList tags;
};

[[nodiscard]] QString buildVersionSortKey(const QString& version);
[[nodiscard]] VersionExtractResult extractVersionAndTags(const QString& title);
[[nodiscard]] QString extractEmbeddedImdbId(const QString& title);

} // namespace btsearcher::detail

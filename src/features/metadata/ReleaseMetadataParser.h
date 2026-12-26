// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/TorrentResult.h"

#include <QString>
#include <QStringList>
#include <QtTypes>

namespace btsearcher {

struct VideoQualityInfo {
    QString label;
    int score = 0;
    QString codecTag;
};

struct AudioQualityInfo {
    QString label;
    int score = 0;
};

class ReleaseMetadataParser {
public:
    static void enrich(TorrentResult& result);

    [[nodiscard]] static qint64 parseSizeToBytes(const QString& sizeText);
    [[nodiscard]] static QString buildVersionSortKey(const QString& version);

    [[nodiscard]] static VideoQualityInfo parseVideoQuality(const QString& title);
    [[nodiscard]] static AudioQualityInfo parseAudioQuality(const QString& title);
};

} // namespace btsearcher

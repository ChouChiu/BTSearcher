// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QtTypes>

namespace btsearcher {

struct TorrentResult {
    QString id;
    QString providerId;
    QString providerName;
    QString title;
    QString detailUrl;
    QString magnetUri;
    QString torrentDownloadUrl;
    QString infoHash;
    bool isDirectDownload = false;
    Category category = Category::Other;
    qint64 sizeBytes = -1;
    int seeders = -1;
    int leechers = -1;
    QDateTime uploadTime;
    QString version;
    QString versionSortKey;
    QString releaseGroup;
    int seasonNumber = -1;
    double episodeNumber = -1.0;
    double episodeEnd = -1.0;
    bool isEpisodeBatch = false;
    QString episodeLabel;
    QString videoQuality;
    int videoQualityScore = 0;
    QString audioQuality;
    int audioQualityScore = 0;
    double rating = -1.0;
    QString imdbId;
    QString tmdbId;
    QString bangumiId;
    QString anilistId;
    QString vndbId;
    QString posterUrl;
    QString overview;
    double relevanceScore = 0.0;
    QStringList extraTags;
    QStringList mergedProviders;
    QStringList mergedProviderIds;
    QString favoriteNote;
    QDateTime savedAt;

    bool operator==(const TorrentResult&) const = default;
};

[[nodiscard]] QString formatSizeBytes(qint64 bytes);
[[nodiscard]] QString normalizeInfoHash(const QString& rawHash);
[[nodiscard]] QString extractInfoHashFromMagnet(const QString& magnet);
void appendUniqueCaseInsensitive(QStringList& list, const QString& value);
[[nodiscard]] QString normalizeTitleForDedup(const QString& title);
void mergeTorrentResultDuplicate(TorrentResult& primary, const TorrentResult& incoming);
[[nodiscard]] QString buildMagnetUri(const QString& infoHash, const QString& displayName = {},
                                     const QStringList& trackers = {});

} // namespace btsearcher

Q_DECLARE_METATYPE(btsearcher::TorrentResult)

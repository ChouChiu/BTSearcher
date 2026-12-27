// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/ReleaseMetadataParser.h"

#include "features/metadata/internal/EpisodeGroupParser.h"
#include "features/metadata/internal/QualityParser.h"
#include "features/metadata/internal/SizeParser.h"
#include "features/metadata/internal/VersionParser.h"

namespace btsearcher {
namespace {

void appendUniqueTag(QStringList& tags, const QString& tag) {
    const QString trimmed = tag.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : tags) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    tags.append(trimmed);
}

} // namespace

qint64 ReleaseMetadataParser::parseSizeToBytes(const QString& sizeText) {
    return detail::parseSizeToBytes(sizeText);
}

QString ReleaseMetadataParser::buildVersionSortKey(const QString& version) {
    return detail::buildVersionSortKey(version);
}

VideoQualityInfo ReleaseMetadataParser::parseVideoQuality(const QString& title) {
    return detail::parseVideoQuality(title);
}

AudioQualityInfo ReleaseMetadataParser::parseAudioQuality(const QString& title) {
    return detail::parseAudioQuality(title);
}

EpisodeInfo ReleaseMetadataParser::parseReleaseGroupAndEpisode(const QString& title) {
    return detail::parseReleaseGroupAndEpisode(title);
}

void ReleaseMetadataParser::enrich(TorrentResult& result) {
    const QString title = result.title.trimmed();
    if (title.isEmpty()) {
        if (!result.version.isEmpty() && result.versionSortKey.isEmpty()) {
            result.versionSortKey = buildVersionSortKey(result.version);
        }
        return;
    }

    if (result.imdbId.isEmpty()) {
        const QString embeddedImdb = detail::extractEmbeddedImdbId(title);
        if (!embeddedImdb.isEmpty()) {
            result.imdbId = embeddedImdb;
        }
    }

    const VideoQualityInfo video = parseVideoQuality(title);
    if (video.score > 0 && (result.videoQualityScore <= 0 || result.videoQuality.isEmpty())) {
        result.videoQuality = video.label;
        result.videoQualityScore = video.score;
    }
    if (!video.codecTag.isEmpty()) {
        appendUniqueTag(result.extraTags, video.codecTag);
    }

    const AudioQualityInfo audio = parseAudioQuality(title);
    if (audio.score > 0 && (result.audioQualityScore <= 0 || result.audioQuality.isEmpty())) {
        result.audioQuality = audio.label;
        result.audioQualityScore = audio.score;
    }

    const EpisodeInfo ep = parseReleaseGroupAndEpisode(title);
    if (result.releaseGroup.isEmpty() && !ep.releaseGroup.isEmpty()) {
        result.releaseGroup = ep.releaseGroup;
    }
    if (result.seasonNumber < 0 && ep.seasonNumber >= 0) {
        result.seasonNumber = ep.seasonNumber;
    }
    if (result.episodeNumber < 0.0 && ep.episodeNumber >= 0.0) {
        result.episodeNumber = ep.episodeNumber;
    }
    if (result.episodeEnd < 0.0 && ep.episodeEnd >= 0.0) {
        result.episodeEnd = ep.episodeEnd;
    }
    if (!result.isEpisodeBatch && ep.isBatch) {
        result.isEpisodeBatch = true;
    }
    if (result.episodeLabel.isEmpty() && !ep.episodeLabel.isEmpty()) {
        result.episodeLabel = ep.episodeLabel;
    }

    const detail::VersionExtractResult versionRes = detail::extractVersionAndTags(title);
    for (const QString& tag : versionRes.tags) {
        appendUniqueTag(result.extraTags, tag);
    }
    if (result.version.isEmpty() && !versionRes.version.isEmpty()) {
        result.version = versionRes.version;
    }
    if (!result.version.isEmpty() && result.versionSortKey.isEmpty()) {
        result.versionSortKey = buildVersionSortKey(result.version);
    }
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SubtitleGroupBuilder.h"

#include "features/search/TorrentSortComparator.h"

#include <QHash>
#include <QMap>
#include <QSet>

#include <re2/re2.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace btsearcher {
namespace {

int episodeBucket(const TorrentResult& item) noexcept {
    if (item.episodeNumber >= 0.0 && !item.isEpisodeBatch) {
        return 0;
    }
    if (item.isEpisodeBatch && item.episodeNumber >= 0.0) {
        return 1;
    }
    if (!item.episodeLabel.isEmpty()) {
        return 2;
    }
    return 3;
}

int compareGroupField(TorrentSortField field, Qt::SortOrder order, const SubtitleGroupNode& lhs,
                      const SubtitleGroupNode& rhs) {
    switch (field) {
    case TorrentSortField::Seeders:
        return compareOptionalValues(lhs.maxSeeders >= 0, rhs.maxSeeders >= 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.maxSeeders, rhs.maxSeeders); });
    case TorrentSortField::Size:
        return compareOptionalValues(lhs.totalSizeBytes >= 0, rhs.totalSizeBytes >= 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.totalSizeBytes, rhs.totalSizeBytes); });
    case TorrentSortField::UploadTime:
        return compareOptionalValues(
            lhs.latestUploadTime.isValid(), rhs.latestUploadTime.isValid(), order, [&lhs, &rhs]() {
                return compareInt64(lhs.latestUploadTime.toMSecsSinceEpoch(), rhs.latestUploadTime.toMSecsSinceEpoch());
            });
    case TorrentSortField::VideoQuality:
        return compareOptionalValues(lhs.bestVideoScore > 0, rhs.bestVideoScore > 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.bestVideoScore, rhs.bestVideoScore); });
    case TorrentSortField::AudioQuality:
        return compareOptionalValues(lhs.bestAudioScore > 0, rhs.bestAudioScore > 0, order,
                                     [&lhs, &rhs]() { return compareInt64(lhs.bestAudioScore, rhs.bestAudioScore); });
    case TorrentSortField::Rating:
        return compareOptionalValues(lhs.bestRating >= 0.0, rhs.bestRating >= 0.0, order,
                                     [&lhs, &rhs]() { return compareDouble(lhs.bestRating, rhs.bestRating); });
    case TorrentSortField::Relevance:
        return compareOptionalValues(true, true, order, [&lhs, &rhs]() {
            return compareDouble(lhs.bestRelevanceScore, rhs.bestRelevanceScore);
        });
    case TorrentSortField::Version:
        return compareOptionalValues(
            !lhs.bestVersionSortKey.isEmpty(), !rhs.bestVersionSortKey.isEmpty(), order,
            [&lhs, &rhs]() { return compareStringCI(lhs.bestVersionSortKey, rhs.bestVersionSortKey); });
    case TorrentSortField::Title:
        return compareOptionalValues(!lhs.displayName.isEmpty(), !rhs.displayName.isEmpty(), order,
                                     [&lhs, &rhs]() { return compareStringCI(lhs.displayName, rhs.displayName); });
    case TorrentSortField::Site:
        return compareOptionalValues(!lhs.distinctSites.isEmpty(), !rhs.distinctSites.isEmpty(), order, [&lhs, &rhs]() {
            if (lhs.distinctSites.size() != rhs.distinctSites.size()) {
                return compareInt64(lhs.distinctSites.size(), rhs.distinctSites.size());
            }
            return compareStringCI(lhs.distinctSites.first(), rhs.distinctSites.first());
        });
    }
    return 0;
}

int compareEpisodeOrder(const TorrentResult& lhs, const TorrentResult& rhs, Qt::SortOrder order) noexcept {
    const int lhsSeason = lhs.seasonNumber < 0 ? 0 : lhs.seasonNumber;
    const int rhsSeason = rhs.seasonNumber < 0 ? 0 : rhs.seasonNumber;
    int cmp = 0;
    if (lhsSeason != rhsSeason) {
        cmp = (lhsSeason < rhsSeason) ? -1 : 1;
    } else if (const int epCmp = compareDouble(lhs.episodeNumber, rhs.episodeNumber); epCmp != 0) {
        cmp = epCmp;
    } else {
        cmp = compareDouble(lhs.episodeEnd, rhs.episodeEnd);
    }
    return (order == Qt::AscendingOrder) ? cmp : -cmp;
}

void recordDistinctEpisodes(const TorrentResult& item, QSet<QString>& episodeKeys) {
    if (item.episodeNumber < 0.0) {
        return;
    }
    const int season = item.seasonNumber < 0 ? 0 : item.seasonNumber;
    if (item.isEpisodeBatch && item.episodeEnd >= item.episodeNumber &&
        (item.episodeEnd - item.episodeNumber) <= 500.0) {
        const int startEp = static_cast<int>(std::floor(item.episodeNumber));
        const int endEp = static_cast<int>(std::floor(item.episodeEnd));
        for (int ep = startEp; ep <= endEp; ++ep) {
            episodeKeys.insert(
                QStringLiteral("s%1e%2").arg(season).arg(QString::number(static_cast<double>(ep), 'f', 1)));
        }
        return;
    }
    episodeKeys.insert(QStringLiteral("s%1e%2").arg(season).arg(QString::number(item.episodeNumber, 'f', 1)));
}

SubtitleScript detectSubtitleScript(const QString& title) {
    if (title.isEmpty()) {
        return SubtitleScript::None;
    }

    const std::string utf8 = title.toUtf8().toStdString();

    static const re2::RE2 kDualRe(
        R"((?i)(简繁|繁简|簡繁|繁簡|简日繁|簡日繁|chs\s*[&+_/-]\s*cht|cht\s*[&+_/-]\s*chs|gb\s*[&+_/-]\s*big5|big5\s*[&+_/-]\s*gb))");
    if (re2::RE2::PartialMatch(utf8, kDualRe)) {
        return SubtitleScript::Dual;
    }

    static const re2::RE2 kSimpRe(
        R"((?i)(简体|简中|简日|简英|简内|简外|简双|简粤|(?:^|[^A-Za-z0-9])(?:chs(?:[_-]?jp)?|sc|zh[_-](?:cn|hans))(?:$|[^A-Za-z0-9])|[\[\(【（_\-/\s]gb[\]\)】）_\-/]))");
    static const re2::RE2 kTradRe(
        R"((?i)(繁體|繁体|繁中|繁日|繁英|繁内|繁外|繁雙|繁双|繁粤|正體|(?:^|[^A-Za-z0-9])(?:cht(?:[_-]?jp)?|tc|big5|zh[_-](?:tw|hk|hant))(?:$|[^A-Za-z0-9])))");

    const bool explicitSimp = re2::RE2::PartialMatch(utf8, kSimpRe);
    const bool explicitTrad = re2::RE2::PartialMatch(utf8, kTradRe);
    if (explicitSimp && explicitTrad) {
        return SubtitleScript::Dual;
    }
    if (explicitSimp) {
        return SubtitleScript::Simplified;
    }
    if (explicitTrad) {
        return SubtitleScript::Traditional;
    }

    static const QString kSimpChars = QStringLiteral("体会学动双语组画无规脑国开关风书时间梦恋樱");
    static const QString kTradChars = QStringLiteral("體會學動雙語組畫無規腦國開關風書時間夢戀櫻");
    int simpHits = 0;
    int tradHits = 0;
    for (const QChar ch : title) {
        if (kSimpChars.contains(ch)) {
            ++simpHits;
        } else if (kTradChars.contains(ch)) {
            ++tradHits;
        }
    }
    if (simpHits > 0 && tradHits == 0) {
        return SubtitleScript::Simplified;
    }
    if (tradHits > 0 && simpHits == 0) {
        return SubtitleScript::Traditional;
    }
    return SubtitleScript::None;
}

} // namespace

std::vector<SubtitleGroupNode> SubtitleGroupBuilder::build(const QList<TorrentResult>& items,
                                                           const SubtitleGroupBuildOptions& options) {
    struct RawEntry {
        TorrentResult item;
        QString trimmedGroup;
        QString baseKey;
        bool uncategorized = false;
        SubtitleScript script = SubtitleScript::None;
    };

    struct BaseScriptPresence {
        bool hasSimplified = false;
        bool hasTraditional = false;
    };

    std::vector<RawEntry> rawEntries;
    rawEntries.reserve(static_cast<std::size_t>(items.size()));
    QHash<QString, BaseScriptPresence> basePresence;

    for (const TorrentResult& item : items) {
        RawEntry entry;
        entry.item = item;
        entry.trimmedGroup = item.releaseGroup.trimmed();
        entry.uncategorized = entry.trimmedGroup.isEmpty();
        entry.baseKey = entry.uncategorized ? QString() : entry.trimmedGroup.toLower();
        entry.script = detectSubtitleScript(item.title);

        if (!entry.uncategorized) {
            auto& presence = basePresence[entry.baseKey];
            if (entry.script == SubtitleScript::Simplified) {
                presence.hasSimplified = true;
            } else if (entry.script == SubtitleScript::Traditional) {
                presence.hasTraditional = true;
            }
        }
        rawEntries.push_back(std::move(entry));
    }

    struct GroupAccumulator {
        SubtitleGroupNode node;
        QMap<QString, int> spellingCounts;
        QStringList spellingOrder;
        QHash<QString, std::size_t> hashToChildIndex;
        QHash<QString, std::size_t> titleToChildIndex;
    };

    QHash<QString, std::size_t> keyToIndex;
    std::vector<GroupAccumulator> accumulators;

    for (const RawEntry& raw : rawEntries) {
        const TorrentResult& item = raw.item;
        SubtitleScript effectiveScript = SubtitleScript::None;
        QString normKey = raw.baseKey;
        if (!raw.uncategorized) {
            const BaseScriptPresence presence = basePresence.value(raw.baseKey);
            if (presence.hasSimplified && presence.hasTraditional) {
                effectiveScript = raw.script;
                if (effectiveScript != SubtitleScript::None) {
                    normKey += QStringLiteral("#%1").arg(static_cast<int>(effectiveScript));
                }
            }
        }

        auto it = keyToIndex.constFind(normKey);
        if (it == keyToIndex.constEnd()) {
            const std::size_t newIdx = accumulators.size();
            keyToIndex.insert(normKey, newIdx);
            GroupAccumulator acc;
            acc.node.normalizedKey = normKey;
            acc.node.subtitleScript = effectiveScript;
            acc.node.isUncategorized = raw.uncategorized;
            accumulators.push_back(std::move(acc));
            it = keyToIndex.constFind(normKey);
        }

        GroupAccumulator& acc = accumulators[it.value()];
        if (!raw.uncategorized) {
            if (!acc.spellingCounts.contains(raw.trimmedGroup)) {
                acc.spellingOrder.append(raw.trimmedGroup);
            }
            acc.spellingCounts[raw.trimmedGroup] = acc.spellingCounts.value(raw.trimmedGroup, 0) + 1;
        }

        const QString siteName = effectiveSiteName(item);
        const QString normHash = normalizeInfoHash(item.infoHash);
        const QString normTitle = normalizeTitleForDedup(item.title);
        if (options.deduplicateByHash) {
            std::optional<std::size_t> matchedIndex;
            if (!normHash.isEmpty()) {
                if (const auto hashIt = acc.hashToChildIndex.constFind(normHash);
                    hashIt != acc.hashToChildIndex.constEnd()) {
                    matchedIndex = hashIt.value();
                }
            }
            if (!matchedIndex.has_value() && !normTitle.isEmpty()) {
                if (const auto titleIt = acc.titleToChildIndex.constFind(normTitle);
                    titleIt != acc.titleToChildIndex.constEnd()) {
                    matchedIndex = titleIt.value();
                }
            }

            if (matchedIndex.has_value()) {
                SubtitleGroupChild& existing = acc.node.children[*matchedIndex];
                mergeTorrentResultDuplicate(existing.result, item);
                existing.mergedProviders.clear();
                for (const QString& prov : existing.result.mergedProviders) {
                    appendUniqueCaseInsensitive(existing.mergedProviders, prov);
                }
                appendUniqueCaseInsensitive(existing.mergedProviders, effectiveSiteName(existing.result));
                if (!normHash.isEmpty()) {
                    acc.hashToChildIndex.insert(normHash, *matchedIndex);
                }
                if (const QString mergedHash = normalizeInfoHash(existing.result.infoHash); !mergedHash.isEmpty()) {
                    acc.hashToChildIndex.insert(mergedHash, *matchedIndex);
                }
                if (!normTitle.isEmpty() && !acc.titleToChildIndex.contains(normTitle)) {
                    acc.titleToChildIndex.insert(normTitle, *matchedIndex);
                }
                continue;
            }

            const std::size_t nextChildIdx = acc.node.children.size();
            if (!normHash.isEmpty()) {
                acc.hashToChildIndex.insert(normHash, nextChildIdx);
            }
            if (!normTitle.isEmpty() && !acc.titleToChildIndex.contains(normTitle)) {
                acc.titleToChildIndex.insert(normTitle, nextChildIdx);
            }
        }

        SubtitleGroupChild child;
        child.result = item;
        for (const QString& prov : item.mergedProviders) {
            appendUniqueCaseInsensitive(child.mergedProviders, prov);
        }
        appendUniqueCaseInsensitive(child.mergedProviders, siteName);
        acc.node.children.push_back(std::move(child));
    }

    std::vector<SubtitleGroupNode> groups;
    groups.reserve(accumulators.size());

    for (auto& acc : accumulators) {
        SubtitleGroupNode& node = acc.node;
        if (!node.isUncategorized) {
            QString bestSpelling;
            int bestCount = -1;
            for (const QString& spelling : acc.spellingOrder) {
                const int count = acc.spellingCounts.value(spelling, 0);
                if (count > bestCount) {
                    bestCount = count;
                    bestSpelling = spelling;
                }
            }
            node.displayName = bestSpelling;
        }

        QSet<QString> distinctEpisodes;
        qint64 knownSizeSum = 0;
        bool hasKnownSize = false;

        for (const SubtitleGroupChild& child : node.children) {
            const TorrentResult& item = child.result;
            recordDistinctEpisodes(item, distinctEpisodes);

            if (item.sizeBytes >= 0) {
                knownSizeSum += item.sizeBytes;
                hasKnownSize = true;
            }
            node.maxSeeders = std::max(item.seeders, node.maxSeeders);
            if (item.videoQualityScore > node.bestVideoScore && !item.videoQuality.isEmpty()) {
                node.bestVideoScore = item.videoQualityScore;
                node.bestVideoQuality = item.videoQuality;
            }
            node.bestAudioScore = std::max(item.audioQualityScore, node.bestAudioScore);
            node.bestRating = std::max(item.rating, node.bestRating);
            node.bestRelevanceScore = std::max(item.relevanceScore, node.bestRelevanceScore);
            const QString verKey = effectiveVersionSortKey(item);
            if (!verKey.isEmpty() &&
                (node.bestVersionSortKey.isEmpty() || compareStringCI(verKey, node.bestVersionSortKey) > 0)) {
                node.bestVersionSortKey = verKey;
            }
            if (item.uploadTime.isValid() &&
                (!node.latestUploadTime.isValid() || item.uploadTime > node.latestUploadTime)) {
                node.latestUploadTime = item.uploadTime;
            }
            for (const QString& site : child.mergedProviders) {
                appendUniqueCaseInsensitive(node.distinctSites, site);
            }
        }

        node.distinctEpisodeCount = static_cast<int>(distinctEpisodes.size());
        node.totalSizeBytes = hasKnownSize ? knownSizeSum : -1;

        std::ranges::sort(node.children, [&options](const SubtitleGroupChild& lhsEntry,
                                                    const SubtitleGroupChild& rhsEntry) {
            const TorrentResult& lhs = lhsEntry.result;
            const TorrentResult& rhs = rhsEntry.result;

            const int lhsBucket = episodeBucket(lhs);
            const int rhsBucket = episodeBucket(rhs);
            if (lhsBucket != rhsBucket) {
                return lhsBucket < rhsBucket;
            }

            if (lhsBucket == 0 || lhsBucket == 1) {
                if (const int epCmp = compareEpisodeOrder(lhs, rhs, options.episodeOrder); epCmp != 0) {
                    return epCmp < 0;
                }
            } else if (lhsBucket == 2) {
                if (const int labelCmp = QString::compare(lhs.episodeLabel, rhs.episodeLabel, Qt::CaseInsensitive);
                    labelCmp != 0) {
                    return (options.episodeOrder == Qt::AscendingOrder) ? (labelCmp < 0) : (labelCmp > 0);
                }
            }

            if (const int primaryCmp = compareTorrentResultField(options.primaryField, options.primaryOrder, lhs, rhs);
                primaryCmp != 0) {
                return primaryCmp < 0;
            }
            if (options.secondaryField != options.primaryField) {
                if (const int secondaryCmp =
                        compareTorrentResultField(options.secondaryField, options.secondaryOrder, lhs, rhs);
                    secondaryCmp != 0) {
                    return secondaryCmp < 0;
                }
            }
            if (lhs.videoQualityScore != rhs.videoQualityScore) {
                return lhs.videoQualityScore > rhs.videoQualityScore;
            }
            if (lhs.seeders != rhs.seeders) {
                return lhs.seeders > rhs.seeders;
            }
            return QString::compare(lhs.title, rhs.title, Qt::CaseInsensitive) < 0;
        });

        groups.push_back(std::move(node));
    }

    std::ranges::sort(groups, [&options](const SubtitleGroupNode& lhs, const SubtitleGroupNode& rhs) {
        if (lhs.isUncategorized != rhs.isUncategorized) {
            return !lhs.isUncategorized;
        }
        if (const int primaryCmp = compareGroupField(options.primaryField, options.primaryOrder, lhs, rhs);
            primaryCmp != 0) {
            return primaryCmp < 0;
        }
        if (options.secondaryField != options.primaryField) {
            if (const int secondaryCmp = compareGroupField(options.secondaryField, options.secondaryOrder, lhs, rhs);
                secondaryCmp != 0) {
                return secondaryCmp < 0;
            }
        }
        if (lhs.distinctEpisodeCount != rhs.distinctEpisodeCount) {
            return lhs.distinctEpisodeCount > rhs.distinctEpisodeCount;
        }
        if (lhs.children.size() != rhs.children.size()) {
            return lhs.children.size() > rhs.children.size();
        }
        if (lhs.maxSeeders != rhs.maxSeeders) {
            return lhs.maxSeeders > rhs.maxSeeders;
        }
        if (const int nameCmp = QString::compare(lhs.displayName, rhs.displayName, Qt::CaseInsensitive); nameCmp != 0) {
            return nameCmp < 0;
        }
        return static_cast<int>(lhs.subtitleScript) < static_cast<int>(rhs.subtitleScript);
    });

    return groups;
}

} // namespace btsearcher

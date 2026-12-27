// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SubtitleGroupTreeModel.h"

#include "features/search/TorrentTableModel.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QHash>
#include <QMap>
#include <QPalette>
#include <QRegularExpression>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <limits>

namespace btsearcher {
namespace {

constexpr quintptr kRootInternalId = std::numeric_limits<quintptr>::max();

QString emDash() {
    return QStringLiteral("\u2014");
}

bool isActivePaletteDark() {
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

QColor blendColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha));
}

QColor mutedTreeTextColor() {
    const QPalette pal = QApplication::palette();
    return blendColors(pal.color(QPalette::Base), pal.color(QPalette::Text), 0.58);
}

QColor groupRowBackgroundColor() {
    const QPalette pal = QApplication::palette();
    const bool dark = isActivePaletteDark();
    return blendColors(pal.color(QPalette::Base), pal.color(QPalette::Highlight), dark ? 0.11 : 0.06);
}

QString siteDisplayText(const TorrentResult& item) {
    return !item.providerName.isEmpty() ? item.providerName : item.providerId;
}

QString formatSeedersLeechers(int seeders, int leechers) {
    if (seeders < 0 && leechers < 0) {
        return emDash();
    }
    const QString sText = seeders >= 0 ? QString::number(seeders) : emDash();
    const QString lText = leechers >= 0 ? QString::number(leechers) : emDash();
    return QStringLiteral("%1 / %2").arg(sText, lText);
}

QColor seederColorForCount(int seeders) {
    const bool darkPalette = isActivePaletteDark();
    if (seeders >= 20) {
        return darkPalette ? QColor(QStringLiteral("#4ade80")) : QColor(QStringLiteral("#15803d"));
    }
    if (seeders > 0) {
        return darkPalette ? QColor(QStringLiteral("#fbbf24")) : QColor(QStringLiteral("#b45309"));
    }
    return darkPalette ? QColor(QStringLiteral("#f87171")) : QColor(QStringLiteral("#b91c1c"));
}

int columnSemanticFor(int column) noexcept {
    switch (column) {
    case SubtitleGroupTreeModel::ColVideoQuality:
        return static_cast<int>(TorrentTableModel::SemanticVideoQuality);
    case SubtitleGroupTreeModel::ColAudioQuality:
        return static_cast<int>(TorrentTableModel::SemanticAudioQuality);
    case SubtitleGroupTreeModel::ColSeeders:
        return static_cast<int>(TorrentTableModel::SemanticSeeders);
    default:
        return static_cast<int>(TorrentTableModel::SemanticDefault);
    }
}

void appendUniqueCaseInsensitive(QStringList& list, const QString& value) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : list) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    list.append(trimmed);
}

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

int compareDoubleEps(double lhs, double rhs) noexcept {
    constexpr double kEps = 1e-6;
    if (std::abs(lhs - rhs) <= kEps) {
        return 0;
    }
    return (lhs < rhs) ? -1 : 1;
}

int compareEpisodeOrder(const TorrentResult& lhs, const TorrentResult& rhs, Qt::SortOrder order) noexcept {
    const int lhsSeason = lhs.seasonNumber < 0 ? 0 : lhs.seasonNumber;
    const int rhsSeason = rhs.seasonNumber < 0 ? 0 : rhs.seasonNumber;
    int cmp = 0;
    if (lhsSeason != rhsSeason) {
        cmp = (lhsSeason < rhsSeason) ? -1 : 1;
    } else if (const int epCmp = compareDoubleEps(lhs.episodeNumber, rhs.episodeNumber); epCmp != 0) {
        cmp = epCmp;
    } else {
        cmp = compareDoubleEps(lhs.episodeEnd, rhs.episodeEnd);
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

int detectSubtitleScriptCode(const QString& title) {
    // 0 = None, 1 = Simplified, 2 = Traditional, 3 = Dual (CHS+CHT in one release)
    if (title.isEmpty()) {
        return 0;
    }

    static const QRegularExpression kDualRe(
        QStringLiteral(
            R"((简繁|繁简|簡繁|繁簡|简日繁|簡日繁|chs\s*[&+_/-]\s*cht|cht\s*[&+_/-]\s*chs|gb\s*[&+_/-]\s*big5|big5\s*[&+_/-]\s*gb))"),
        QRegularExpression::CaseInsensitiveOption);
    if (kDualRe.match(title).hasMatch()) {
        return 3;
    }

    static const QRegularExpression kSimpRe(
        QStringLiteral(
            R"((简体|简中|简日|简英|简内|简外|简双|简粤|(?<![A-Za-z0-9])(chs(?:[_-]?jp)?|sc|zh[_-](?:cn|hans))(?![A-Za-z0-9])|[\[\(【（_\-/\s]gb[\]\)】）_\-/]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kTradRe(
        QStringLiteral(
            R"((繁體|繁体|繁中|繁日|繁英|繁内|繁外|繁雙|繁双|繁粤|正體|(?<![A-Za-z0-9])(cht(?:[_-]?jp)?|tc|big5|zh[_-](?:tw|hk|hant))(?![A-Za-z0-9])))"),
        QRegularExpression::CaseInsensitiveOption);

    const bool explicitSimp = kSimpRe.match(title).hasMatch();
    const bool explicitTrad = kTradRe.match(title).hasMatch();
    if (explicitSimp && explicitTrad) {
        return 3;
    }
    if (explicitSimp) {
        return 1;
    }
    if (explicitTrad) {
        return 2;
    }

    // Script fallback for CJK titles lacking an explicit [CHS]/[CHT] tag (e.g. 规制解除版 vs 規制解除版).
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
        return 1;
    }
    if (tradHits > 0 && simpHits == 0) {
        return 2;
    }
    return 0;
}

} // namespace

SubtitleGroupTreeModel::SubtitleGroupTreeModel(QObject* parent) : QAbstractItemModel(parent) {}

void SubtitleGroupTreeModel::setSourceProxyModel(TorrentProxyModel* proxyModel) {
    if (m_sourceProxy == proxyModel) {
        return;
    }

    disconnectSource();
    m_sourceProxy = proxyModel;

    if (m_sourceProxy != nullptr) {
        connect(m_sourceProxy, &QAbstractItemModel::modelReset, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::layoutChanged, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::rowsInserted, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::rowsRemoved, this, &SubtitleGroupTreeModel::scheduleRebuild);
        connect(m_sourceProxy, &QAbstractItemModel::dataChanged, this, &SubtitleGroupTreeModel::scheduleRebuild);
    }

    rebuildNow();
}

TorrentProxyModel* SubtitleGroupTreeModel::sourceProxyModel() const noexcept {
    return m_sourceProxy;
}

void SubtitleGroupTreeModel::setEpisodeSortOrder(Qt::SortOrder order) {
    if (m_episodeSortOrder == order) {
        return;
    }
    m_episodeSortOrder = order;
    rebuildNow();
}

Qt::SortOrder SubtitleGroupTreeModel::episodeSortOrder() const noexcept {
    return m_episodeSortOrder;
}

void SubtitleGroupTreeModel::setDeduplicateByHash(bool enabled) {
    if (m_deduplicateByHash == enabled) {
        return;
    }
    m_deduplicateByHash = enabled;
    rebuildNow();
}

bool SubtitleGroupTreeModel::deduplicateByHash() const noexcept {
    return m_deduplicateByHash;
}

void SubtitleGroupTreeModel::setFavoriteIds(const QSet<QString>& favoriteIds) {
    m_favoriteIds = favoriteIds;
    for (std::size_t g = 0; g < m_groups.size(); ++g) {
        const auto childCount = static_cast<int>(m_groups[g].children.size());
        if (childCount > 0) {
            const QModelIndex parentIdx = createIndex(static_cast<int>(g), 0, kRootInternalId);
            emit dataChanged(index(0, ColGroupOrTitle, parentIdx), index(childCount - 1, ColGroupOrTitle, parentIdx),
                             {Qt::DisplayRole, TorrentTableModel::FavoriteRole});
        }
    }
}

void SubtitleGroupTreeModel::setFavorite(const QString& id, bool fav) {
    if (id.isEmpty()) {
        return;
    }
    const bool alreadyFav = m_favoriteIds.contains(id);
    if (alreadyFav == fav) {
        return;
    }

    if (fav) {
        m_favoriteIds.insert(id);
    } else {
        m_favoriteIds.remove(id);
    }

    for (std::size_t g = 0; g < m_groups.size(); ++g) {
        const auto& children = m_groups[g].children;
        const QModelIndex parentIdx = createIndex(static_cast<int>(g), 0, kRootInternalId);
        for (std::size_t c = 0; c < children.size(); ++c) {
            if (children[c].result.id == id) {
                const QModelIndex childIdx = index(static_cast<int>(c), ColGroupOrTitle, parentIdx);
                emit dataChanged(childIdx, childIdx, {Qt::DisplayRole, TorrentTableModel::FavoriteRole});
            }
        }
    }
}

bool SubtitleGroupTreeModel::isFavorite(const QString& id) const {
    return !id.isEmpty() && m_favoriteIds.contains(id);
}

void SubtitleGroupTreeModel::disconnectSource() {
    if (m_sourceProxy != nullptr) {
        disconnect(m_sourceProxy, nullptr, this, nullptr);
    }
}

void SubtitleGroupTreeModel::scheduleRebuild() {
    if (m_rebuildScheduled) {
        return;
    }
    m_rebuildScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_rebuildScheduled) {
            rebuildNow();
        }
    });
}

void SubtitleGroupTreeModel::rebuildNow() {
    m_rebuildScheduled = false;

    beginResetModel();
    m_groups.clear();

    if (m_sourceProxy == nullptr) {
        endResetModel();
        return;
    }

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

    const int rowCount = m_sourceProxy->rowCount();
    std::vector<RawEntry> rawEntries;
    rawEntries.reserve(static_cast<std::size_t>(std::max(0, rowCount)));
    QHash<QString, BaseScriptPresence> basePresence;

    for (int row = 0; row < rowCount; ++row) {
        const QVariant var = m_sourceProxy->data(m_sourceProxy->index(row, 0), TorrentTableModel::ResultRole);
        if (!var.canConvert<TorrentResult>()) {
            continue;
        }
        RawEntry entry;
        entry.item = var.value<TorrentResult>();
        entry.trimmedGroup = entry.item.releaseGroup.trimmed();
        entry.uncategorized = entry.trimmedGroup.isEmpty();
        entry.baseKey = entry.uncategorized ? QString() : entry.trimmedGroup.toLower();
        entry.script = static_cast<SubtitleScript>(detectSubtitleScriptCode(entry.item.title));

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

    struct GroupBuilder {
        GroupNode node;
        QMap<QString, int> spellingCounts;
        QStringList spellingOrder;
        QHash<QString, std::size_t> hashToChildIndex;
        QHash<QString, std::size_t> titleToChildIndex;
    };

    QHash<QString, std::size_t> keyToBuilderIndex;
    std::vector<GroupBuilder> builders;

    for (const RawEntry& raw : rawEntries) {
        const TorrentResult& item = raw.item;
        const QString& trimmedGroup = raw.trimmedGroup;
        const bool uncategorized = raw.uncategorized;

        SubtitleScript effectiveScript = SubtitleScript::None;
        QString normKey = raw.baseKey;
        if (!uncategorized) {
            const BaseScriptPresence presence = basePresence.value(raw.baseKey);
            if (presence.hasSimplified && presence.hasTraditional) {
                effectiveScript = raw.script;
                if (effectiveScript != SubtitleScript::None) {
                    normKey += QStringLiteral("#%1").arg(static_cast<int>(effectiveScript));
                }
            }
        }

        auto it = keyToBuilderIndex.constFind(normKey);
        if (it == keyToBuilderIndex.constEnd()) {
            const std::size_t newIdx = builders.size();
            keyToBuilderIndex.insert(normKey, newIdx);
            GroupBuilder builder;
            builder.node.normalizedKey = normKey;
            builder.node.subtitleScript = effectiveScript;
            builder.node.isUncategorized = uncategorized;
            builders.push_back(std::move(builder));
            it = keyToBuilderIndex.constFind(normKey);
        }

        GroupBuilder& builder = builders[it.value()];
        if (!uncategorized) {
            if (!builder.spellingCounts.contains(trimmedGroup)) {
                builder.spellingOrder.append(trimmedGroup);
            }
            builder.spellingCounts[trimmedGroup] = builder.spellingCounts.value(trimmedGroup, 0) + 1;
        }

        const QString siteName = siteDisplayText(item);
        const QString normHash = normalizeInfoHash(item.infoHash);
        const QString normTitle = normalizeTitleForDedup(item.title);
        if (m_deduplicateByHash) {
            std::optional<std::size_t> matchedIndex;
            if (!normHash.isEmpty()) {
                if (const auto hashIt = builder.hashToChildIndex.constFind(normHash);
                    hashIt != builder.hashToChildIndex.constEnd()) {
                    matchedIndex = hashIt.value();
                }
            }
            if (!matchedIndex.has_value() && !normTitle.isEmpty()) {
                if (const auto titleIt = builder.titleToChildIndex.constFind(normTitle);
                    titleIt != builder.titleToChildIndex.constEnd()) {
                    matchedIndex = titleIt.value();
                }
            }

            if (matchedIndex.has_value()) {
                ChildEntry& existing = builder.node.children[*matchedIndex];
                mergeTorrentResultDuplicate(existing.result, item);
                existing.mergedProviders.clear();
                for (const QString& prov : existing.result.mergedProviders) {
                    appendUniqueCaseInsensitive(existing.mergedProviders, prov);
                }
                appendUniqueCaseInsensitive(existing.mergedProviders, siteDisplayText(existing.result));
                if (!normHash.isEmpty()) {
                    builder.hashToChildIndex.insert(normHash, *matchedIndex);
                }
                const QString mergedHash = normalizeInfoHash(existing.result.infoHash);
                if (!mergedHash.isEmpty()) {
                    builder.hashToChildIndex.insert(mergedHash, *matchedIndex);
                }
                if (!normTitle.isEmpty() && !builder.titleToChildIndex.contains(normTitle)) {
                    builder.titleToChildIndex.insert(normTitle, *matchedIndex);
                }
                continue;
            }

            const std::size_t nextChildIdx = builder.node.children.size();
            if (!normHash.isEmpty()) {
                builder.hashToChildIndex.insert(normHash, nextChildIdx);
            }
            if (!normTitle.isEmpty() && !builder.titleToChildIndex.contains(normTitle)) {
                builder.titleToChildIndex.insert(normTitle, nextChildIdx);
            }
        }

        ChildEntry entry;
        entry.result = item;
        for (const QString& prov : item.mergedProviders) {
            appendUniqueCaseInsensitive(entry.mergedProviders, prov);
        }
        appendUniqueCaseInsensitive(entry.mergedProviders, siteName);
        builder.node.children.push_back(std::move(entry));
    }

    m_groups.reserve(builders.size());
    const Qt::SortOrder episodeOrder = m_episodeSortOrder;

    for (auto& builder : builders) {
        GroupNode& node = builder.node;

        if (!node.isUncategorized) {
            QString bestSpelling;
            int bestCount = -1;
            for (const QString& spelling : builder.spellingOrder) {
                const int count = builder.spellingCounts.value(spelling, 0);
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

        for (const ChildEntry& child : node.children) {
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

        std::ranges::sort(node.children, [episodeOrder](const ChildEntry& lhsEntry, const ChildEntry& rhsEntry) {
            const TorrentResult& lhs = lhsEntry.result;
            const TorrentResult& rhs = rhsEntry.result;

            const int lhsBucket = episodeBucket(lhs);
            const int rhsBucket = episodeBucket(rhs);
            if (lhsBucket != rhsBucket) {
                return lhsBucket < rhsBucket;
            }

            if (lhsBucket == 0 || lhsBucket == 1) {
                if (const int epCmp = compareEpisodeOrder(lhs, rhs, episodeOrder); epCmp != 0) {
                    return epCmp < 0;
                }
            } else if (lhsBucket == 2) {
                if (const int labelCmp = QString::compare(lhs.episodeLabel, rhs.episodeLabel, Qt::CaseInsensitive);
                    labelCmp != 0) {
                    return (episodeOrder == Qt::AscendingOrder) ? (labelCmp < 0) : (labelCmp > 0);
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

        m_groups.push_back(std::move(node));
    }

    std::ranges::sort(m_groups, [](const GroupNode& lhs, const GroupNode& rhs) {
        if (lhs.isUncategorized != rhs.isUncategorized) {
            return !lhs.isUncategorized;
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

    endResetModel();
}

void SubtitleGroupTreeModel::retranslateHeaders() {
    emit headerDataChanged(Qt::Horizontal, 0, ColCount - 1);
    if (!m_groups.empty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_groups.size()) - 1, ColCount - 1), {Qt::DisplayRole});
    }
}

bool SubtitleGroupTreeModel::isGroupIndex(const QModelIndex& index) const {
    return index.isValid() && index.internalId() == kRootInternalId && index.row() >= 0 &&
           static_cast<std::size_t>(index.row()) < m_groups.size();
}

std::optional<TorrentResult> SubtitleGroupTreeModel::resultForIndex(const QModelIndex& index) const {
    if (!index.isValid() || index.internalId() == kRootInternalId) {
        return std::nullopt;
    }
    const auto groupRow = static_cast<std::size_t>(index.internalId());
    if (groupRow >= m_groups.size()) {
        return std::nullopt;
    }
    const auto& children = m_groups[groupRow].children;
    if (index.row() < 0 || static_cast<std::size_t>(index.row()) >= children.size()) {
        return std::nullopt;
    }
    return children[static_cast<std::size_t>(index.row())].result;
}

QList<TorrentResult> SubtitleGroupTreeModel::groupResults(const QModelIndex& groupIndex) const {
    QList<TorrentResult> results;
    if (!isGroupIndex(groupIndex)) {
        return results;
    }
    const auto& children = m_groups[static_cast<std::size_t>(groupIndex.row())].children;
    results.reserve(static_cast<qsizetype>(children.size()));
    for (const ChildEntry& child : children) {
        results.append(child.result);
    }
    return results;
}

QString SubtitleGroupTreeModel::groupName(const QModelIndex& groupIndex) const {
    if (!isGroupIndex(groupIndex)) {
        return {};
    }
    const GroupNode& group = m_groups[static_cast<std::size_t>(groupIndex.row())];
    if (group.isUncategorized) {
        return tr("Uncategorized");
    }
    switch (group.subtitleScript) {
    case SubtitleScript::Simplified:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Simplified"));
    case SubtitleScript::Traditional:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Traditional"));
    case SubtitleScript::Dual:
        return QStringLiteral("%1 \u00B7 %2").arg(group.displayName, tr("Dual"));
    case SubtitleScript::None:
        return group.displayName;
    }
    return group.displayName;
}

int SubtitleGroupTreeModel::groupCount() const noexcept {
    return static_cast<int>(m_groups.size());
}

QModelIndex SubtitleGroupTreeModel::index(int row, int column, const QModelIndex& parent) const {
    if (row < 0 || column < 0 || column >= ColCount) {
        return {};
    }

    if (!parent.isValid()) {
        if (static_cast<std::size_t>(row) >= m_groups.size()) {
            return {};
        }
        return createIndex(row, column, kRootInternalId);
    }

    if (parent.column() != 0 || parent.internalId() != kRootInternalId) {
        return {};
    }

    const auto groupRow = static_cast<std::size_t>(parent.row());
    if (groupRow >= m_groups.size() || static_cast<std::size_t>(row) >= m_groups[groupRow].children.size()) {
        return {};
    }
    return createIndex(row, column, static_cast<quintptr>(groupRow));
}

QModelIndex SubtitleGroupTreeModel::parent(const QModelIndex& child) const {
    if (!child.isValid() || child.internalId() == kRootInternalId) {
        return {};
    }
    const auto groupRow = static_cast<std::size_t>(child.internalId());
    if (groupRow >= m_groups.size()) {
        return {};
    }
    return createIndex(static_cast<int>(groupRow), 0, kRootInternalId);
}

int SubtitleGroupTreeModel::rowCount(const QModelIndex& parent) const {
    if (!parent.isValid()) {
        return static_cast<int>(m_groups.size());
    }
    if (parent.column() != 0 || parent.internalId() != kRootInternalId) {
        return 0;
    }
    const auto groupRow = static_cast<std::size_t>(parent.row());
    if (groupRow >= m_groups.size()) {
        return 0;
    }
    return static_cast<int>(m_groups[groupRow].children.size());
}

int SubtitleGroupTreeModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid() && parent.column() != 0) {
        return 0;
    }
    return ColCount;
}

QVariant SubtitleGroupTreeModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.column() < 0 || index.column() >= ColCount) {
        return {};
    }

    if (index.internalId() == kRootInternalId) {
        const auto groupRow = static_cast<std::size_t>(index.row());
        if (groupRow >= m_groups.size()) {
            return {};
        }
        const GroupNode& group = m_groups[groupRow];

        switch (role) {
        case TorrentTableModel::VideoScoreRole:
            return group.bestVideoScore;
        case TorrentTableModel::AudioScoreRole:
            return 0;
        case TorrentTableModel::SeedersRole:
            return group.maxSeeders;
        case TorrentTableModel::LeechersRole:
            return -1;
        case TorrentTableModel::ColumnSemanticRole:
            return columnSemanticFor(index.column());
        case TorrentTableModel::IsGroupRowRole:
            return true;
        default:
            break;
        }

        if (role == Qt::DisplayRole) {
            switch (index.column()) {
            case ColGroupOrTitle:
                return QStringLiteral("%1 (%2)").arg(groupName(index)).arg(group.children.size());
            case ColEpisode:
                if (group.distinctEpisodeCount > 0) {
                    return tr("%1 ep(s)").arg(group.distinctEpisodeCount);
                }
                return tr("%1 item(s)").arg(group.children.size());
            case ColSite:
                if (group.distinctSites.size() > 1) {
                    return tr("%1 site(s)").arg(group.distinctSites.size());
                }
                return group.distinctSites.isEmpty() ? QString() : group.distinctSites.first();
            case ColSize:
                return group.totalSizeBytes >= 0 ? formatSizeBytes(group.totalSizeBytes) : emDash();
            case ColSeeders:
                return group.maxSeeders >= 0 ? QString::number(group.maxSeeders) : emDash();
            case ColVideoQuality:
                return group.bestVideoQuality.isEmpty() ? emDash() : group.bestVideoQuality;
            case ColAudioQuality:
                return QString();
            case ColUploadTime:
                return group.latestUploadTime.isValid()
                           ? group.latestUploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                           : emDash();
            default:
                return {};
            }
        }

        if (role == Qt::BackgroundRole) {
            return QBrush(groupRowBackgroundColor());
        }

        if (role == Qt::FontRole && index.column() == ColGroupOrTitle) {
            QFont boldFont;
            boldFont.setBold(true);
            return boldFont;
        }

        if (role == Qt::TextAlignmentRole) {
            switch (index.column()) {
            case ColSize:
            case ColSeeders:
                return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
            case ColEpisode:
            case ColVideoQuality:
            case ColAudioQuality:
            case ColUploadTime:
                return static_cast<int>(Qt::AlignCenter);
            default:
                return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
            }
        }

        if (role == Qt::ForegroundRole) {
            switch (index.column()) {
            case ColEpisode:
            case ColSite:
            case ColUploadTime:
                return mutedTreeTextColor();
            case ColSize:
                return group.totalSizeBytes < 0 ? QVariant(mutedTreeTextColor()) : QVariant();
            case ColVideoQuality:
                return group.bestVideoQuality.isEmpty() ? QVariant(mutedTreeTextColor()) : QVariant();
            case ColSeeders:
                return group.maxSeeders >= 0 ? QVariant(seederColorForCount(group.maxSeeders))
                                             : QVariant(mutedTreeTextColor());
            default:
                return {};
            }
        }

        if (role == Qt::ToolTipRole) {
            if (index.column() == ColSite && !group.distinctSites.isEmpty()) {
                return group.distinctSites.join(QStringLiteral(", "));
            }
            if (index.column() == ColSeeders && group.maxSeeders >= 0) {
                return tr("Max seeders: %1").arg(group.maxSeeders);
            }
            if (index.column() == ColUploadTime && group.latestUploadTime.isValid()) {
                return group.latestUploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
            }
        }

        return {};
    }

    const auto groupRow = static_cast<std::size_t>(index.internalId());
    if (groupRow >= m_groups.size()) {
        return {};
    }
    const auto& children = m_groups[groupRow].children;
    if (index.row() < 0 || static_cast<std::size_t>(index.row()) >= children.size()) {
        return {};
    }

    const ChildEntry& child = children[static_cast<std::size_t>(index.row())];
    const TorrentResult& item = child.result;
    const bool fav = !item.id.isEmpty() && m_favoriteIds.contains(item.id);

    switch (role) {
    case TorrentTableModel::ResultRole:
        return QVariant::fromValue(item);
    case TorrentTableModel::ProviderIdRole:
        return item.providerId;
    case TorrentTableModel::SizeBytesRole:
        return item.sizeBytes;
    case TorrentTableModel::SeedersRole:
        return item.seeders;
    case TorrentTableModel::LeechersRole:
        return item.leechers;
    case TorrentTableModel::RatingRole:
        return item.rating;
    case TorrentTableModel::VideoScoreRole:
        return item.videoQualityScore;
    case TorrentTableModel::AudioScoreRole:
        return item.audioQualityScore;
    case TorrentTableModel::CategoryRole:
        return QVariant::fromValue(item.category);
    case TorrentTableModel::FavoriteRole:
        return fav;
    case TorrentTableModel::ColumnSemanticRole:
        return columnSemanticFor(index.column());
    case TorrentTableModel::IsGroupRowRole:
        return false;
    default:
        break;
    }

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColGroupOrTitle:
            return fav ? (QStringLiteral("\u2605 ") + item.title) : item.title;
        case ColEpisode:
            return item.episodeLabel.isEmpty() ? emDash() : item.episodeLabel;
        case ColSite: {
            QString primarySite = siteDisplayText(item);
            if (child.mergedProviders.size() > 1) {
                return QStringLiteral("%1 (+%2)").arg(primarySite).arg(child.mergedProviders.size() - 1);
            }
            return primarySite;
        }
        case ColSize:
            return item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : emDash();
        case ColSeeders:
            return formatSeedersLeechers(item.seeders, item.leechers);
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? emDash() : item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? emDash() : item.audioQuality;
        case ColUploadTime:
            return item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                                             : emDash();
        default:
            return {};
        }
    }

    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColSize:
        case ColSeeders:
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        case ColEpisode:
        case ColVideoQuality:
        case ColAudioQuality:
        case ColUploadTime:
            return static_cast<int>(Qt::AlignCenter);
        default:
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    if (role == Qt::ForegroundRole) {
        switch (index.column()) {
        case ColSite:
        case ColUploadTime:
            return mutedTreeTextColor();
        case ColEpisode:
            return item.episodeLabel.isEmpty() ? QVariant(mutedTreeTextColor()) : QVariant();
        case ColSize:
            return item.sizeBytes < 0 ? QVariant(mutedTreeTextColor()) : QVariant();
        case ColVideoQuality:
            return item.videoQuality.isEmpty() ? QVariant(mutedTreeTextColor()) : QVariant();
        case ColAudioQuality:
            return item.audioQuality.isEmpty() ? QVariant(mutedTreeTextColor()) : QVariant();
        case ColSeeders:
            if (item.seeders >= 0) {
                return seederColorForCount(item.seeders);
            }
            return mutedTreeTextColor();
        default:
            break;
        }
    }

    if (role == Qt::ToolTipRole) {
        switch (index.column()) {
        case ColGroupOrTitle:
            return item.title;
        case ColSite:
            if (child.mergedProviders.size() > 1) {
                return tr("Available on: %1").arg(child.mergedProviders.join(QStringLiteral(", ")));
            }
            return siteDisplayText(item);
        case ColSeeders:
            if (item.seeders >= 0 || item.leechers >= 0) {
                const QString sText = item.seeders >= 0 ? QString::number(item.seeders) : emDash();
                const QString lText = item.leechers >= 0 ? QString::number(item.leechers) : emDash();
                return tr("Seeders: %1 / Leechers: %2").arg(sText, lText);
            }
            break;
        case ColUploadTime:
            if (item.uploadTime.isValid()) {
                return item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
            }
            break;
        case ColVideoQuality:
            return item.videoQuality;
        case ColAudioQuality:
            return item.audioQuality;
        default:
            break;
        }
    }

    return {};
}

QVariant SubtitleGroupTreeModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractItemModel::headerData(section, orientation, role);
    }

    switch (section) {
    case ColGroupOrTitle:
        return tr("Group / Title");
    case ColEpisode:
        return tr("Episode");
    case ColSite:
        return tr("Site");
    case ColSize:
        return tr("Size");
    case ColSeeders:
        return tr("Seeders");
    case ColVideoQuality:
        return tr("Video Quality");
    case ColAudioQuality:
        return tr("Audio Quality");
    case ColUploadTime:
        return tr("Upload Time");
    default:
        return {};
    }
}

Qt::ItemFlags SubtitleGroupTreeModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

} // namespace btsearcher

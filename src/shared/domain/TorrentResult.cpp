// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/TorrentResult.h"

#include <QByteArray>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cstdint>

namespace btsearcher {
namespace {

int base32CharValue(char ch) noexcept {
    if (ch >= 'A' && ch <= 'Z') {
        return ch - 'A';
    }
    if (ch >= 'a' && ch <= 'z') {
        return ch - 'a';
    }
    if (ch >= '2' && ch <= '7') {
        return 26 + (ch - '2');
    }
    return -1;
}

bool isHex40(const QString& text) noexcept {
    if (text.size() != 40) {
        return false;
    }
    return std::ranges::all_of(text, [](QChar ch) noexcept {
        const ushort u = ch.unicode();
        return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
    });
}

void appendUniqueCI(QStringList& list, const QString& value) {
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

QString effectiveProviderDisplay(const TorrentResult& item) {
    return !item.providerName.trimmed().isEmpty() ? item.providerName.trimmed() : item.providerId.trimmed();
}

bool isRicherRepresentative(const TorrentResult& candidate, const TorrentResult& existing) noexcept {
    if (candidate.seeders != existing.seeders) {
        return candidate.seeders > existing.seeders;
    }
    const bool candHasSize = candidate.sizeBytes > 0;
    const bool existHasSize = existing.sizeBytes > 0;
    if (candHasSize != existHasSize) {
        return candHasSize;
    }
    const bool candHasMagnet = !candidate.magnetUri.trimmed().isEmpty();
    const bool existHasMagnet = !existing.magnetUri.trimmed().isEmpty();
    if (candHasMagnet != existHasMagnet) {
        return candHasMagnet;
    }
    const bool candHasTorrent = !candidate.torrentDownloadUrl.trimmed().isEmpty();
    const bool existHasTorrent = !existing.torrentDownloadUrl.trimmed().isEmpty();
    if (candHasTorrent != existHasTorrent) {
        return candHasTorrent;
    }
    if (candidate.sizeBytes != existing.sizeBytes) {
        return candidate.sizeBytes > existing.sizeBytes;
    }
    if (candidate.videoQualityScore != existing.videoQualityScore) {
        return candidate.videoQualityScore > existing.videoQualityScore;
    }
    if (candidate.audioQualityScore != existing.audioQualityScore) {
        return candidate.audioQualityScore > existing.audioQualityScore;
    }
    return false;
}

void backfillMissingFields(TorrentResult& winner, const TorrentResult& donor) {
    if (winner.infoHash.trimmed().isEmpty() && !donor.infoHash.trimmed().isEmpty()) {
        winner.infoHash = normalizeInfoHash(donor.infoHash);
    }
    if (winner.magnetUri.trimmed().isEmpty() && !donor.magnetUri.trimmed().isEmpty()) {
        winner.magnetUri = donor.magnetUri;
    }
    if (winner.torrentDownloadUrl.trimmed().isEmpty() && !donor.torrentDownloadUrl.trimmed().isEmpty()) {
        winner.torrentDownloadUrl = donor.torrentDownloadUrl;
    }
    if (winner.detailUrl.trimmed().isEmpty() && !donor.detailUrl.trimmed().isEmpty()) {
        winner.detailUrl = donor.detailUrl;
    }
    if (winner.sizeBytes < 0 && donor.sizeBytes >= 0) {
        winner.sizeBytes = donor.sizeBytes;
    }
    if (winner.seeders < 0 && donor.seeders >= 0) {
        winner.seeders = donor.seeders;
    }
    if (winner.leechers < 0 && donor.leechers >= 0) {
        winner.leechers = donor.leechers;
    }
    if (!winner.uploadTime.isValid() && donor.uploadTime.isValid()) {
        winner.uploadTime = donor.uploadTime;
    }
    if (winner.rating < 0.0 && donor.rating >= 0.0) {
        winner.rating = donor.rating;
    }
    if (winner.version.isEmpty() && !donor.version.isEmpty()) {
        winner.version = donor.version;
        winner.versionSortKey = donor.versionSortKey;
    }
    if (winner.releaseGroup.isEmpty() && !donor.releaseGroup.isEmpty()) {
        winner.releaseGroup = donor.releaseGroup;
    }
    if (winner.episodeLabel.isEmpty() && !donor.episodeLabel.isEmpty()) {
        winner.seasonNumber = donor.seasonNumber;
        winner.episodeNumber = donor.episodeNumber;
        winner.episodeEnd = donor.episodeEnd;
        winner.isEpisodeBatch = donor.isEpisodeBatch;
        winner.episodeLabel = donor.episodeLabel;
    }
    if (winner.videoQuality.isEmpty() && !donor.videoQuality.isEmpty()) {
        winner.videoQuality = donor.videoQuality;
        winner.videoQualityScore = donor.videoQualityScore;
    }
    if (winner.audioQuality.isEmpty() && !donor.audioQuality.isEmpty()) {
        winner.audioQuality = donor.audioQuality;
        winner.audioQualityScore = donor.audioQualityScore;
    }
    if (winner.imdbId.isEmpty() && !donor.imdbId.isEmpty()) {
        winner.imdbId = donor.imdbId;
    }
    if (winner.tmdbId.isEmpty() && !donor.tmdbId.isEmpty()) {
        winner.tmdbId = donor.tmdbId;
    }
    if (winner.bangumiId.isEmpty() && !donor.bangumiId.isEmpty()) {
        winner.bangumiId = donor.bangumiId;
    }
    if (winner.anilistId.isEmpty() && !donor.anilistId.isEmpty()) {
        winner.anilistId = donor.anilistId;
    }
    if (winner.vndbId.isEmpty() && !donor.vndbId.isEmpty()) {
        winner.vndbId = donor.vndbId;
    }
    if (winner.posterUrl.isEmpty() && !donor.posterUrl.isEmpty()) {
        winner.posterUrl = donor.posterUrl;
    }
    if (winner.overview.isEmpty() && !donor.overview.isEmpty()) {
        winner.overview = donor.overview;
    }
    for (const QString& tag : donor.extraTags) {
        appendUniqueCI(winner.extraTags, tag);
    }
}

} // namespace

QString formatSizeBytes(qint64 bytes) {
    if (bytes < 0) {
        return QStringLiteral("-");
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }

    static constexpr std::array<const char*, 5> kUnits = {"B", "KB", "MB", "GB", "TB"};
    auto value = static_cast<double>(bytes);
    std::size_t unitIndex = 0;
    while (value >= 1024.0 && unitIndex + 1 < kUnits.size()) {
        value /= 1024.0;
        ++unitIndex;
    }

    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', 2), QLatin1String(kUnits[unitIndex]));
}

QString normalizeInfoHash(const QString& rawHash) {
    QString trimmed = rawHash.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    static constexpr QLatin1StringView kBtihPrefix("urn:btih:");
    if (trimmed.startsWith(kBtihPrefix, Qt::CaseInsensitive)) {
        trimmed = trimmed.mid(kBtihPrefix.size()).trimmed();
    }

    if (isHex40(trimmed)) {
        return trimmed.toLower();
    }

    // RFC 4648 Base32 BTIH (32 chars = 160 bits = 20 bytes = 40 hex chars), commonly emitted by DMHY/AcgnX RSS.
    if (trimmed.size() == 32) {
        QByteArray decoded;
        decoded.reserve(20);
        std::uint32_t bitBuffer = 0;
        int bitCount = 0;
        bool validBase32 = true;
        for (const QChar ch : trimmed) {
            if (ch.unicode() > 127) {
                validBase32 = false;
                break;
            }
            const int val = base32CharValue(static_cast<char>(ch.unicode()));
            if (val < 0) {
                validBase32 = false;
                break;
            }
            bitBuffer = (bitBuffer << 5U) | static_cast<std::uint32_t>(val);
            bitCount += 5;
            if (bitCount >= 8) {
                bitCount -= 8;
                decoded.append(static_cast<char>((bitBuffer >> static_cast<unsigned>(bitCount)) & 0xFFU));
            }
        }
        if (validBase32 && decoded.size() == 20) {
            return QString::fromLatin1(decoded.toHex());
        }
    }

    return trimmed.toLower();
}

QString normalizeTitleForDedup(const QString& title) {
    QString out;
    out.reserve(title.size());
    bool lastSpace = true;
    for (QChar ch : title) {
        if (ch == QChar(0x3010) || ch == QChar(0xFF3B)) { // 【 or ［
            ch = QLatin1Char('[');
        } else if (ch == QChar(0x3011) || ch == QChar(0xFF3D)) { // 】 or ］
            ch = QLatin1Char(']');
        } else if (ch == QChar(0xFF08)) { // （
            ch = QLatin1Char('(');
        } else if (ch == QChar(0xFF09)) { // ）
            ch = QLatin1Char(')');
        }
        if (ch.isSpace()) {
            if (!lastSpace) {
                out.append(QLatin1Char(' '));
                lastSpace = true;
            }
        } else {
            out.append(ch.toLower());
            lastSpace = false;
        }
    }
    if (out.endsWith(QLatin1Char(' '))) {
        out.chop(1);
    }
    return out;
}

void mergeTorrentResultDuplicate(TorrentResult& primary, const TorrentResult& incoming) {
    QStringList providers;
    for (const QString& name : primary.mergedProviders) {
        appendUniqueCI(providers, name);
    }
    appendUniqueCI(providers, effectiveProviderDisplay(primary));
    for (const QString& name : incoming.mergedProviders) {
        appendUniqueCI(providers, name);
    }
    appendUniqueCI(providers, effectiveProviderDisplay(incoming));

    QStringList providerIds;
    for (const QString& id : primary.mergedProviderIds) {
        appendUniqueCI(providerIds, id);
    }
    appendUniqueCI(providerIds, primary.providerId);
    for (const QString& id : incoming.mergedProviderIds) {
        appendUniqueCI(providerIds, id);
    }
    appendUniqueCI(providerIds, incoming.providerId);

    if (isRicherRepresentative(incoming, primary)) {
        TorrentResult winner = incoming;
        backfillMissingFields(winner, primary);
        primary = std::move(winner);
    } else {
        backfillMissingFields(primary, incoming);
    }

    // Keep the primary's own provider display name first for clear "Primary (+N)" formatting.
    QStringList orderedProviders;
    appendUniqueCI(orderedProviders, effectiveProviderDisplay(primary));
    for (const QString& name : providers) {
        appendUniqueCI(orderedProviders, name);
    }
    primary.mergedProviders = std::move(orderedProviders);
    primary.mergedProviderIds = std::move(providerIds);
}

QString buildMagnetUri(const QString& infoHash, const QString& displayName, const QStringList& trackers) {
    QString trimmedHash = infoHash.trimmed();
    if (trimmedHash.isEmpty()) {
        return {};
    }
    if (trimmedHash.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
        return trimmedHash;
    }

    QString uri = QStringLiteral("magnet:?xt=urn:btih:") + normalizeInfoHash(trimmedHash);
    const QString trimmedName = displayName.trimmed();
    if (!trimmedName.isEmpty()) {
        uri += QStringLiteral("&dn=") + QString::fromLatin1(QUrl::toPercentEncoding(trimmedName));
    }

    for (const QString& tracker : trackers) {
        const QString trimmedTracker = tracker.trimmed();
        if (!trimmedTracker.isEmpty()) {
            uri += QStringLiteral("&tr=") + QString::fromLatin1(QUrl::toPercentEncoding(trimmedTracker));
        }
    }

    return uri;
}

} // namespace btsearcher

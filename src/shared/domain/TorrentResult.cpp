// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/TorrentResult.h"

#include <QUrl>

#include <array>

namespace btsearcher {

QString formatSizeBytes(qint64 bytes) {
    if (bytes < 0) {
        return QStringLiteral("-");
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }

    static constexpr std::array<const char*, 5> kUnits = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    std::size_t unitIndex = 0;
    while (value >= 1024.0 && unitIndex + 1 < kUnits.size()) {
        value /= 1024.0;
        ++unitIndex;
    }

    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', 2), QLatin1String(kUnits[unitIndex]));
}

QString buildMagnetUri(const QString& infoHash, const QString& displayName, const QStringList& trackers) {
    const QString trimmedHash = infoHash.trimmed();
    if (trimmedHash.isEmpty()) {
        return {};
    }
    if (trimmedHash.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
        return trimmedHash;
    }

    QString uri = QStringLiteral("magnet:?xt=urn:btih:") + trimmedHash.toLower();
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

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/internal/SizeParser.h"

#include <re2/re2.h>

#include <cmath>
#include <limits>
#include <string>

namespace btsearcher::detail {

qint64 parseSizeToBytes(const QString& sizeText) {
    QString cleaned = sizeText;
    cleaned.replace(QChar(0x00A0), QLatin1Char(' '));
    cleaned.replace(QChar(0x202F), QLatin1Char(' '));
    cleaned.replace(QChar(0x2009), QLatin1Char(' '));
    cleaned = cleaned.trimmed();
    if (cleaned.isEmpty()) {
        return -1;
    }

    static const RE2 kSizeRe(R"(^([0-9][0-9\s.,]*)\s*([A-Za-z\p{Cyrillic}]+)?$)");
    std::string rawNum;
    std::string rawUnit;
    const std::string utf8 = cleaned.toStdString();
    if (!RE2::FullMatch(utf8, kSizeRe, &rawNum, &rawUnit)) {
        return -1;
    }

    QString numPart = QString::fromStdString(rawNum).trimmed();
    const QString unitPart = QString::fromStdString(rawUnit).trimmed().toLower();

    numPart.remove(QLatin1Char(' '));
    if (numPart.isEmpty()) {
        return -1;
    }

    const qsizetype lastDot = numPart.lastIndexOf(QLatin1Char('.'));
    const qsizetype lastComma = numPart.lastIndexOf(QLatin1Char(','));

    if (lastDot >= 0 && lastComma >= 0) {
        if (lastComma > lastDot) {
            numPart.remove(QLatin1Char('.'));
            numPart.replace(QLatin1Char(','), QLatin1Char('.'));
        } else {
            numPart.remove(QLatin1Char(','));
        }
    } else if (lastComma >= 0) {
        const qsizetype commaCount = numPart.count(QLatin1Char(','));
        const bool isBytesUnit = unitPart.isEmpty() || unitPart == QLatin1String("b") ||
                                 unitPart == QLatin1String("byte") || unitPart == QLatin1String("bytes") ||
                                 unitPart == QStringLiteral("б") || unitPart == QStringLiteral("байт") ||
                                 unitPart == QStringLiteral("байта") || unitPart == QStringLiteral("байтов");
        if (commaCount > 1) {
            numPart.remove(QLatin1Char(','));
        } else if (isBytesUnit && (numPart.size() - lastComma - 1) == 3) {
            numPart.remove(QLatin1Char(','));
        } else {
            numPart.replace(QLatin1Char(','), QLatin1Char('.'));
        }
    } else if (numPart.count(QLatin1Char('.')) > 1) {
        numPart.remove(QLatin1Char('.'));
    }

    bool ok = false;
    const double value = numPart.toDouble(&ok);
    if (!ok || !std::isfinite(value) || value < 0.0) {
        return -1;
    }

    constexpr qint64 kKiB = 1024LL;
    constexpr qint64 kMiB = kKiB * 1024LL;
    constexpr qint64 kGiB = kMiB * 1024LL;
    constexpr qint64 kTiB = kGiB * 1024LL;
    constexpr qint64 kPiB = kTiB * 1024LL;

    qint64 multiplier = 0;
    if (unitPart.isEmpty() || unitPart == QLatin1String("b") || unitPart == QLatin1String("byte") ||
        unitPart == QLatin1String("bytes") || unitPart == QStringLiteral("б") || unitPart == QStringLiteral("байт") ||
        unitPart == QStringLiteral("байта") || unitPart == QStringLiteral("байтов")) {
        multiplier = 1;
    } else if (unitPart == QLatin1String("k") || unitPart == QLatin1String("kb") || unitPart == QLatin1String("kib") ||
               unitPart == QLatin1String("kbyte") || unitPart == QLatin1String("kbytes") ||
               unitPart == QStringLiteral("к") || unitPart == QStringLiteral("кб") ||
               unitPart == QStringLiteral("киб")) {
        multiplier = kKiB;
    } else if (unitPart == QLatin1String("m") || unitPart == QLatin1String("mb") || unitPart == QLatin1String("mib") ||
               unitPart == QLatin1String("mbyte") || unitPart == QLatin1String("mbytes") ||
               unitPart == QStringLiteral("м") || unitPart == QStringLiteral("мб") ||
               unitPart == QStringLiteral("миб")) {
        multiplier = kMiB;
    } else if (unitPart == QLatin1String("g") || unitPart == QLatin1String("gb") || unitPart == QLatin1String("gib") ||
               unitPart == QLatin1String("gbyte") || unitPart == QLatin1String("gbytes") ||
               unitPart == QStringLiteral("г") || unitPart == QStringLiteral("гб") ||
               unitPart == QStringLiteral("гиб")) {
        multiplier = kGiB;
    } else if (unitPart == QLatin1String("t") || unitPart == QLatin1String("tb") || unitPart == QLatin1String("tib") ||
               unitPart == QLatin1String("tbyte") || unitPart == QLatin1String("tbytes") ||
               unitPart == QStringLiteral("т") || unitPart == QStringLiteral("тб") ||
               unitPart == QStringLiteral("тиб")) {
        multiplier = kTiB;
    } else if (unitPart == QLatin1String("p") || unitPart == QLatin1String("pb") || unitPart == QLatin1String("pib") ||
               unitPart == QStringLiteral("п") || unitPart == QStringLiteral("пб")) {
        multiplier = kPiB;
    } else {
        return -1;
    }

    const double scaled = value * static_cast<double>(multiplier);
    if (!std::isfinite(scaled) || scaled < 0.0 || scaled >= static_cast<double>(std::numeric_limits<qint64>::max())) {
        return -1;
    }

    return static_cast<qint64>(std::llround(scaled));
}

} // namespace btsearcher::detail

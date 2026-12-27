// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/ReleaseMetadataParser.h"

#include <QRegularExpression>

#include <cmath>
#include <limits>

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

void appendUniquePart(QStringList& parts, const QString& part) {
    const QString trimmed = part.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : parts) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    parts.append(trimmed);
}

bool hasMatch(const QRegularExpression& re, const QString& text) {
    return re.match(text).hasMatch();
}

QString trimDecorations(QString value) {
    value = value.trimmed();
    while (!value.isEmpty() &&
           (value.front() == QChar(0x2605) || value.front() == QChar(0x2606) || value.front().isSpace())) {
        value.remove(0, 1);
    }
    while (!value.isEmpty() &&
           (value.back() == QChar(0x2605) || value.back() == QChar(0x2606) || value.back().isSpace())) {
        value.chop(1);
    }
    return value.trimmed();
}

bool isNonGroupTagToken(const QString& rawToken) {
    const QString token = trimDecorations(rawToken);
    if (token.isEmpty()) {
        return true;
    }

    // Pure numbers, episode ranges, or years are never fansub group names.
    static const QRegularExpression kNumericOrRangeRe(
        QStringLiteral(R"(^(?:ep?)?\d{1,4}(?:\.\d)?(?:v\d)?(?:\s*[-~～]\s*(?:ep?)?\d{1,4}(?:\.\d)?)?(?:[话話集完])?$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (kNumericOrRangeRe.match(token).hasMatch()) {
        return true;
    }

    // Season/month announcements like "10月新番", "2024年10月新番", "7月新番".
    static const QRegularExpression kSeasonMonthRe(
        QStringLiteral(R"(^(?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?$)"));
    if (kSeasonMonthRe.match(token).hasMatch()) {
        return true;
    }

    // Common non-group format / quality / language / release-type tags.
    static const QRegularExpression kNonGroupSingleRe(
        QStringLiteral(
            R"(^(?:tv版|无修版|無修版|无修|無修|bd版|web版|新番|动画|動畫|动漫|動漫|番剧|番劇|合集|全集|完结|完結|招募|招募翻译|招募翻譯|招募校对|招募后期|简繁|簡繁|简日|簡日|繁日|简中|簡中|繁中|双语|雙語|简日双语|繁日双语|简繁日|简体内嵌|繁体内嵌|内嵌|内封|外挂|chs|cht|jp|jpn|gb|big5|sub|subs|raw|raws|fin|final|batch|complete|repack|remux|proper|uncensored|censored|ova|oad|sp\d*|movie|剧场版|劇場版|4320p|2160p|1440p|1080[pi]|720[pi]|576[pi]|480[pi]|4k|8k|uhd|fhd|hd|sd|bd|bdrip|bdmv|bluray|blu-ray|web|web-dl|webdl|webrip|hdtv|dvdrip|hevc|avc|av1|x265|x264|h\.?265|h\.?264|10bit|8bit|hi10p|hdr|hdr10|hdr10\+|dv|dovi|mp4|mkv|avi|flac|aac|ac3|ddp|dts|opus|ass|srt|srtx\d+|v\d+)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (kNonGroupSingleRe.match(token).hasMatch()) {
        return true;
    }

    // Composite non-group tags joined by &, +, /, |, space, etc. (e.g. "TV版&无修版", "1080p HEVC 10bit").
    static const QRegularExpression kPartSepRe(QStringLiteral(R"([\s&+/|、，,／]+)"));
    const QStringList parts = token.split(kPartSepRe, Qt::SkipEmptyParts);
    if (parts.size() > 1) {
        bool allNonGroup = true;
        for (const QString& part : parts) {
            if (!kNonGroupSingleRe.match(part).hasMatch() && !kSeasonMonthRe.match(part).hasMatch() &&
                !kNumericOrRangeRe.match(part).hasMatch()) {
                allNonGroup = false;
                break;
            }
        }
        if (allNonGroup) {
            return true;
        }
    }

    return false;
}

bool isExcludedTrailingSceneGroup(const QString& candidate) {
    const QString lower = candidate.trimmed().toLower();
    if (lower.size() < 2 || lower.size() > 24) {
        return true;
    }

    // Pure digits or episode/version tokens (e.g. "-05", "-2024", "-1080p", "-v2").
    static const QRegularExpression kNumericOrUnitRe(
        QStringLiteral(R"(^(?:\d+(?:\.\d+)?|v\d+(?:\.\d+)*|\d{3,4}[pi]|\d+bit|\d+fps|ep?\d+|s\d+e\d+)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (kNumericOrUnitRe.match(lower).hasMatch()) {
        return true;
    }

    static const QRegularExpression kCodecOrTechRe(
        QStringLiteral(
            R"(^(?:dl|rip|web|webdl|webrip|bluray|bdrip|brrip|bdmv|remux|hdtv|dvdrip|hevc|avc|av1|x265|x264|h265|h264|10bit|8bit|hdr|hdr10|dv|dovi|hlg|atmos|truehd|dts|dtshd|ma|flac|aac|ac3|eac3|ddp|dd|opus|mp3|mp4|mkv|avi|repack|proper|internal|extended|unrated|remastered|imax|complete|batch|multi|dual|sub|subs|raw|chs|cht|eng|jpn)$)"),
        QRegularExpression::CaseInsensitiveOption);
    return kCodecOrTechRe.match(lower).hasMatch();
}

QString formatEpisodeNum(double value) {
    const double rounded = std::round(value);
    if (std::abs(value - rounded) < 1e-6) {
        const int intVal = static_cast<int>(rounded);
        if (intVal < 10) {
            return QStringLiteral("0%1").arg(intVal);
        }
        return QString::number(intVal);
    }

    const int whole = static_cast<int>(std::floor(value + 1e-9));
    const int frac = static_cast<int>(std::llround((value - static_cast<double>(whole)) * 10.0));
    const QString wholeStr = (whole < 10) ? QStringLiteral("0%1").arg(whole) : QString::number(whole);
    return QStringLiteral("%1.%2").arg(wholeStr).arg(frac);
}

QString formatSeasonPrefix(int season) {
    if (season < 10) {
        return QStringLiteral("S0%1").arg(season);
    }
    return QStringLiteral("S%1").arg(season);
}

QString formatSingleEpisodeLabel(int season, double episode) {
    if (season >= 0) {
        return formatSeasonPrefix(season) + QLatin1Char('E') + formatEpisodeNum(episode);
    }
    return QStringLiteral("EP") + formatEpisodeNum(episode);
}

QString formatRangeEpisodeLabel(int season, double startEp, double endEp) {
    if (season >= 0) {
        return formatSeasonPrefix(season) + QLatin1Char('E') + formatEpisodeNum(startEp) + QLatin1Char('-') +
               formatEpisodeNum(endEp);
    }
    return QStringLiteral("EP") + formatEpisodeNum(startEp) + QLatin1Char('-') + formatEpisodeNum(endEp);
}

bool isLikelyNonEpisodeNumber(double value) {
    if (!std::isfinite(value) || value < 0.0 || value > 500.0) {
        return true;
    }
    // Reject common resolutions / codecs / audio bitrates if accidentally encountered.
    const int intVal = static_cast<int>(std::round(value));
    return std::abs(value - static_cast<double>(intVal)) < 1e-6 &&
           (intVal == 264 || intVal == 265 || intVal == 320 || intVal == 480);
}

QString extractReleaseGroup(const QString& title) {
    // 1. Inspect leading bracketed tokens: [Group], 【Group】, ［Group］
    static const QRegularExpression kLeadingBracketRe(
        QStringLiteral(R"(^[\s★☆]*(?:\[([^\[\]]+)\]|【([^【】]+)】|［([^［］]+)］))"));

    QString remaining = title.trimmed();
    int inspectedBrackets = 0;
    while (!remaining.isEmpty() && inspectedBrackets < 3) {
        const auto m = kLeadingBracketRe.match(remaining);
        if (!m.hasMatch()) {
            break;
        }
        ++inspectedBrackets;
        QString raw = m.captured(1);
        if (raw.isEmpty()) {
            raw = m.captured(2);
        }
        if (raw.isEmpty()) {
            raw = m.captured(3);
        }
        const QString cleaned = trimDecorations(raw);
        if (!cleaned.isEmpty() && !isNonGroupTagToken(cleaned)) {
            return cleaned;
        }
        remaining = remaining.mid(m.capturedEnd());
    }

    // If the title starts with a bracket that was explicitly a non-group tag (e.g. [TV版&无修版] ...),
    // do not fall through to Western trailing "-Group" extraction unless the title looks like a dot/space scene release
    // without leading CJK tags.
    if (inspectedBrackets > 0) {
        return {};
    }

    // 2. Western scene/P2P trailing "-GroupName" (e.g. Game.of.Thrones.S01E10.2160p.UHD.BluRay.x265-SCOTLUHD)
    QString trimmedForScene = title.trimmed();
    // Strip trailing file extension or trailing [tag]/(tag) suffixes (e.g. ".mkv", "[tt1160419]").
    static const QRegularExpression kTrailingMetaRe(
        QStringLiteral(R"((?:\.(?:mkv|mp4|avi|ts|m2ts|iso)|\s*\[[^\[\]]+\]|\s*\([^()]+\))+$)"),
        QRegularExpression::CaseInsensitiveOption);
    trimmedForScene.remove(kTrailingMetaRe);
    trimmedForScene = trimmedForScene.trimmed();

    // Require at least one release marker (dot-separated tokens or video/audio/SxxExx tech token)
    // so ordinary hyphenated titles ("Spider-Man") are not misclassified as scene groups.
    static const QRegularExpression kSceneIndicatorRe(
        QStringLiteral(
            R"((?:\b(?:2160p|1080p|720p|480p|4k|uhd|bluray|blu-ray|bdrip|remux|web-dl|webrip|hdtv|x264|x265|hevc|av1|h\.?264|h\.?265|aac|ac3|ddp|dts|truehd|atmos)\b|\bS\d{1,2}E\d{1,3}\b))"),
        QRegularExpression::CaseInsensitiveOption);

    if (kSceneIndicatorRe.match(trimmedForScene).hasMatch()) {
        static const QRegularExpression kTrailingGroupRe(QStringLiteral(R"(-([A-Za-z][A-Za-z0-9]{1,23})$)"));
        if (const auto m = kTrailingGroupRe.match(trimmedForScene); m.hasMatch()) {
            const QString candidate = m.captured(1);
            // Avoid matching the "DL" in "WEB-DL" or "HD" in "DTS-HD".
            const QString beforeDash = trimmedForScene.left(m.capturedStart());
            const bool isCompoundTech = (candidate.compare(QLatin1String("dl"), Qt::CaseInsensitive) == 0 &&
                                         beforeDash.endsWith(QLatin1String("web"), Qt::CaseInsensitive)) ||
                                        (candidate.compare(QLatin1String("hd"), Qt::CaseInsensitive) == 0 &&
                                         beforeDash.endsWith(QLatin1String("dts"), Qt::CaseInsensitive)) ||
                                        (candidate.compare(QLatin1String("10bit"), Qt::CaseInsensitive) == 0);
            if (!isCompoundTech && !isExcludedTrailingSceneGroup(candidate)) {
                return candidate;
            }
        }
    }

    return {};
}

} // namespace

qint64 ReleaseMetadataParser::parseSizeToBytes(const QString& sizeText) {
    QString cleaned = sizeText;
    cleaned.replace(QChar(0x00A0), QLatin1Char(' ')); // NBSP
    cleaned.replace(QChar(0x202F), QLatin1Char(' ')); // Narrow NBSP
    cleaned.replace(QChar(0x2009), QLatin1Char(' ')); // Thin space
    cleaned = cleaned.trimmed();
    if (cleaned.isEmpty()) {
        return -1;
    }

    static const QRegularExpression kSizeRe(QStringLiteral(R"(^([0-9][0-9\s.,]*)\s*([A-Za-zА-Яа-яЁё]+)?$)"),
                                            QRegularExpression::UseUnicodePropertiesOption);
    const auto m = kSizeRe.match(cleaned);
    if (!m.hasMatch()) {
        return -1;
    }

    QString numPart = m.captured(1).trimmed();
    const QString unitPart = m.captured(2).trimmed().toLower();

    // Remove inner spaces (thousands separators like "1 024,5")
    numPart.remove(QLatin1Char(' '));
    if (numPart.isEmpty()) {
        return -1;
    }

    const qsizetype lastDot = numPart.lastIndexOf(QLatin1Char('.'));
    const qsizetype lastComma = numPart.lastIndexOf(QLatin1Char(','));

    if (lastDot >= 0 && lastComma >= 0) {
        if (lastComma > lastDot) {
            // European format: 1.234,56
            numPart.remove(QLatin1Char('.'));
            numPart.replace(QLatin1Char(','), QLatin1Char('.'));
        } else {
            // English format: 1,234.56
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

QString ReleaseMetadataParser::buildVersionSortKey(const QString& version) {
    QString normalized = version.trimmed().toLower();
    if (normalized.isEmpty()) {
        return {};
    }

    // Collapse whitespace runs to a single space.
    static const QRegularExpression kWhitespaceRe(QStringLiteral(R"(\s+)"));
    normalized.replace(kWhitespaceRe, QStringLiteral(" "));

    // Strip leading "v", "ver.", "version " when immediately followed by a digit
    // so "v1.10" and "1.10" share a consistent sort key.
    static const QRegularExpression kLeadingVerPrefixRe(QStringLiteral(R"(^(?:version|ver\.?|v)\s*(?=\d))"));
    normalized.remove(kLeadingVerPrefixRe);

    // Zero-pad every numeric segment to 12 digits for natural ordering.
    static const QRegularExpression kNumberRe(QStringLiteral(R"(\d+)"));
    QString result;
    result.reserve(normalized.size() + 32);

    qsizetype lastPos = 0;
    auto it = kNumberRe.globalMatch(normalized);
    while (it.hasNext()) {
        const auto m = it.next();
        result.append(normalized.mid(lastPos, m.capturedStart() - lastPos));
        const QString digits = m.captured(0);
        if (digits.size() < 12) {
            result.append(QString(12 - digits.size(), QLatin1Char('0')));
        }
        result.append(digits);
        lastPos = m.capturedEnd();
    }
    result.append(normalized.mid(lastPos));
    return result;
}

VideoQualityInfo ReleaseMetadataParser::parseVideoQuality(const QString& title) {
    if (title.trimmed().isEmpty()) {
        return {};
    }

    // Resolution tier (0..5000)
    int resolutionScore = 0;
    QString resolutionLabel;

    static const QRegularExpression k4320Re(QStringLiteral(R"((?<![A-Za-z0-9])(4320p|8k)(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k2160Re(QStringLiteral(R"((?<![A-Za-z0-9])(2160p|4k|uhd)(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k1440Re(QStringLiteral(R"((?<![A-Za-z0-9])(1440p|2k)(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k1080Re(
        QStringLiteral(R"((?<![A-Za-z0-9])(1080[pi]|fhd|full[\s._-]*hd)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k720Re(QStringLiteral(R"((?<![A-Za-z0-9])720[pi](?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kStandaloneHdRe(QStringLiteral(R"((?<![A-Za-z0-9-])hd(?![A-Za-z0-9-]))"),
                                                    QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k576Re(QStringLiteral(R"((?<![A-Za-z0-9])576[pi](?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k480Re(QStringLiteral(R"((?<![A-Za-z0-9])480[pi](?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kSdRe(QStringLiteral(R"((?<![A-Za-z0-9])sd(?![A-Za-z0-9]))"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kCamRe(QStringLiteral(R"((?<![A-Za-z0-9])(hdcam|camrip|cam)(?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kTsRe(QStringLiteral(R"((?<![A-Za-z0-9])(hdts|telesync|tsrip|ts)(?![A-Za-z0-9]))"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kTcRe(QStringLiteral(R"((?<![A-Za-z0-9])(hdtc|telecine|tc)(?![A-Za-z0-9]))"),
                                          QRegularExpression::CaseInsensitiveOption);

    if (hasMatch(k4320Re, title)) {
        resolutionScore = 5000;
        resolutionLabel = QStringLiteral("4320p");
    } else if (hasMatch(k2160Re, title)) {
        resolutionScore = 4000;
        resolutionLabel = QStringLiteral("2160p");
    } else if (hasMatch(k1440Re, title)) {
        resolutionScore = 3000;
        resolutionLabel = QStringLiteral("1440p");
    } else if (hasMatch(k1080Re, title)) {
        resolutionScore = 2000;
        resolutionLabel = QStringLiteral("1080p");
    } else if (hasMatch(k720Re, title)) {
        resolutionScore = 1000;
        resolutionLabel = QStringLiteral("720p");
    } else if (hasMatch(k576Re, title)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("576p");
    } else if (hasMatch(k480Re, title)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("480p");
    } else if (hasMatch(kSdRe, title)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("SD");
    } else if (hasMatch(kCamRe, title)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("CAM");
    } else if (hasMatch(kTsRe, title)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("TS");
    } else if (hasMatch(kTcRe, title)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("TC");
    } else if (hasMatch(kStandaloneHdRe, title)) {
        // Guard against DTS-HD / TrueHD already handled by negative lookbehind on '-',
        // also guard against "DTS HD" / "True HD".
        static const QRegularExpression kAudioHdRe(QStringLiteral(R"((?:dts|true)[\s._-]+hd(?![A-Za-z0-9]))"),
                                                   QRegularExpression::CaseInsensitiveOption);
        if (!hasMatch(kAudioHdRe, title)) {
            resolutionScore = 1000;
            resolutionLabel = QStringLiteral("720p");
        }
    }

    // Source tier (0..400)
    int sourceScore = 0;
    QString sourceLabel;

    static const QRegularExpression kRemuxRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(bd[\s._-]*remux|remux)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kBlurayRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])(uhd[\s._-]*blu[\s._-]*ray|blu[\s._-]*ray|bdrip|brrip|bdmv|bd25|bd50)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWebDlRe(QStringLiteral(R"((?<![A-Za-z0-9])(web[\s._-]*dl|webdl)(?![A-Za-z0-9]))"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kWebRipRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(web[\s._-]*rip|webrip)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHdtvRe(QStringLiteral(R"((?<![A-Za-z0-9])(hdtvrip|hdtv|pdtv)(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDvdRipRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(dvd[\s._-]*rip|dvdrip|dvd5|dvd9)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);

    if (hasMatch(kRemuxRe, title)) {
        sourceScore = 400;
        sourceLabel = QStringLiteral("REMUX");
    } else if (hasMatch(kBlurayRe, title)) {
        sourceScore = 300;
        sourceLabel = QStringLiteral("BluRay");
    } else if (hasMatch(kWebDlRe, title)) {
        sourceScore = 240;
        sourceLabel = QStringLiteral("WEB-DL");
    } else if (hasMatch(kWebRipRe, title)) {
        sourceScore = 200;
        sourceLabel = QStringLiteral("WEBRip");
    } else if (hasMatch(kHdtvRe, title)) {
        sourceScore = 150;
        sourceLabel = QStringLiteral("HDTV");
    } else if (hasMatch(kDvdRipRe, title)) {
        sourceScore = 100;
        sourceLabel = QStringLiteral("DVDRip");
    }

    // Dynamic range tier (0..80)
    int drScore = 0;
    QString drLabel;

    static const QRegularExpression kDvRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(dolby[\s._-]*vision|dovi|dv)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHdr10PlusRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(hdr10\+|hdr10plus)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHdrRe(QStringLiteral(R"((?<![A-Za-z0-9])(hdr10|hdr|hlg)(?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);

    if (hasMatch(kDvRe, title)) {
        drScore = 80;
        drLabel = QStringLiteral("DV");
    } else if (hasMatch(kHdr10PlusRe, title)) {
        drScore = 60;
        drLabel = QStringLiteral("HDR10+");
    } else if (const auto m = kHdrRe.match(title); m.hasMatch()) {
        drScore = 40;
        const QString matched = m.captured(1).toUpper();
        drLabel = (matched == QLatin1String("HLG")) ? QStringLiteral("HLG") : matched;
    }

    // Video codec tier (0..25)
    int codecScore = 0;
    QString codecTag;

    static const QRegularExpression kAv1Re(QStringLiteral(R"((?<![A-Za-z0-9])av1(?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kHevcRe(QStringLiteral(R"((?<![A-Za-z0-9])(hevc|h\.?265|x265)(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAvcRe(QStringLiteral(R"((?<![A-Za-z0-9])(h\.?264|x264|avc)(?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);

    if (hasMatch(kAv1Re, title)) {
        codecScore = 25;
        codecTag = QStringLiteral("AV1");
    } else if (hasMatch(kHevcRe, title)) {
        codecScore = 20;
        codecTag = QStringLiteral("HEVC");
    } else if (hasMatch(kAvcRe, title)) {
        codecScore = 10;
        codecTag = QStringLiteral("H.264");
    }

    const int totalScore = resolutionScore + sourceScore + drScore + codecScore;
    if (totalScore == 0) {
        return {};
    }

    QStringList labelParts;
    if (!resolutionLabel.isEmpty()) {
        labelParts.append(resolutionLabel);
    }
    if (!sourceLabel.isEmpty()) {
        labelParts.append(sourceLabel);
    }
    if (!drLabel.isEmpty()) {
        labelParts.append(drLabel);
    }
    if (labelParts.isEmpty() && !codecTag.isEmpty()) {
        labelParts.append(codecTag);
    }

    return VideoQualityInfo{
        labelParts.join(QLatin1Char(' ')),
        totalScore,
        codecTag,
    };
}

AudioQualityInfo ReleaseMetadataParser::parseAudioQuality(const QString& title) {
    if (title.trimmed().isEmpty()) {
        return {};
    }

    static const QRegularExpression kAtmosRe(QStringLiteral(R"((?<![A-Za-z0-9])atmos(?![A-Za-z0-9]))"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kTrueHdRe(QStringLiteral(R"((?<![A-Za-z0-9])true[\s._-]*hd(?![A-Za-z0-9]))"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDtsXRe(QStringLiteral(R"((?<![A-Za-z0-9])dts[\s._:-]*x(?![A-Za-z0-9]))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDtsHdMaRe(
        QStringLiteral(R"((?<![A-Za-z0-9])dts[\s._-]*hd[\s._-]*(?:ma|master[\s._-]*audio)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kLosslessRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(flac|alac|lpcm|pcm|dsd|lossless)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDtsHdRe(QStringLiteral(R"((?<![A-Za-z0-9])dts[\s._-]*hd(?![A-Za-z0-9]))"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDdpRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])(ddp|dd\+|e[\s._-]*ac[\s._-]*3|eac3|ec[\s._-]*3|dolby[\s._-]*digital[\s._-]*plus)(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kDtsRe(
        QStringLiteral(R"((?<![A-Za-z0-9])dts(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAc3Re(
        QStringLiteral(R"((?<![A-Za-z0-9])(ac[\s._-]*3|dd[\s._-]*(?:5\.1|2\.0)|dolby[\s._-]*digital)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kAacOpusRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(aac|opus|vorbis)(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kMp3320Re(
        QStringLiteral(R"((?<![A-Za-z0-9])(?:mp3[\s._-]*320(?:[\s._-]*kbps)?|320[\s._-]*kbps)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kMp3Re(QStringLiteral(R"((?<![A-Za-z0-9])mp3(?![A-Za-z0-9]))"),
                                           QRegularExpression::CaseInsensitiveOption);

    const bool hasAtmos = hasMatch(kAtmosRe, title);
    const bool hasTrueHd = hasMatch(kTrueHdRe, title);
    const bool hasDdp = hasMatch(kDdpRe, title);

    int codecScore = 0;
    QString codecLabel;

    if (hasTrueHd && hasAtmos) {
        codecScore = 5000;
        codecLabel = QStringLiteral("TrueHD Atmos");
    } else if (hasMatch(kDtsXRe, title)) {
        codecScore = 4800;
        codecLabel = QStringLiteral("DTS:X");
    } else if (hasTrueHd) {
        codecScore = 4500;
        codecLabel = QStringLiteral("TrueHD");
    } else if (hasMatch(kDtsHdMaRe, title)) {
        codecScore = 4400;
        codecLabel = QStringLiteral("DTS-HD MA");
    } else if (const auto m = kLosslessRe.match(title); m.hasMatch()) {
        codecScore = 4000;
        const QString matched = m.captured(1).toLower();
        if (matched == QLatin1String("lossless")) {
            codecLabel = QStringLiteral("Lossless");
        } else {
            codecLabel = matched.toUpper();
        }
    } else if (hasMatch(kDtsHdRe, title)) {
        codecScore = 3500;
        codecLabel = QStringLiteral("DTS-HD");
    } else if ((hasDdp && hasAtmos) || hasAtmos) {
        codecScore = 3200;
        codecLabel = QStringLiteral("DDP Atmos");
    } else if (hasDdp) {
        codecScore = 2800;
        codecLabel = QStringLiteral("DDP");
    } else if (hasMatch(kDtsRe, title)) {
        codecScore = 2500;
        codecLabel = QStringLiteral("DTS");
    } else if (hasMatch(kAc3Re, title)) {
        codecScore = 2000;
        codecLabel = QStringLiteral("AC3");
    } else if (const auto m = kAacOpusRe.match(title); m.hasMatch()) {
        codecScore = 1500;
        const QString matched = m.captured(1).toLower();
        if (matched == QLatin1String("aac")) {
            codecLabel = QStringLiteral("AAC");
        } else if (matched == QLatin1String("opus")) {
            codecLabel = QStringLiteral("Opus");
        } else {
            codecLabel = QStringLiteral("Vorbis");
        }
    } else if (hasMatch(kMp3320Re, title)) {
        codecScore = 1200;
        codecLabel = QStringLiteral("MP3 320");
    } else if (hasMatch(kMp3Re, title)) {
        codecScore = 800;
        codecLabel = QStringLiteral("MP3");
    }

    // Channel layout tier (+200 / +100 / +40).
    // Strip version numbers like "v2.0" or "v1.5.1" first so they are never mistaken for channels.
    static const QRegularExpression kVersionStripRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(?:v|ver\.?|version[\s._-]+)\d+(?:\.\d+)+[a-z]?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    QString channelSearchText = title;
    channelSearchText.replace(kVersionStripRe, QStringLiteral(" "));

    int channelScore = 0;
    QString channelLabel;

    static const QRegularExpression kCh71Re(
        QStringLiteral(
            R"((?:(?<![A-Za-z0-9])|(?<=ddp)|(?<=dd)|(?<=ac3)|(?<=dts)|(?<=aac)|(?<=flac)|(?<=truehd))7\.1(?![0-9]|\.[0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kCh51Re(
        QStringLiteral(
            R"((?:(?<![A-Za-z0-9])|(?<=ddp)|(?<=dd)|(?<=ac3)|(?<=dts)|(?<=aac)|(?<=flac)|(?<=truehd))5\.1(?![0-9]|\.[0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kCh20Re(
        QStringLiteral(
            R"((?:(?<![A-Za-z0-9])|(?<=ddp)|(?<=dd)|(?<=ac3)|(?<=dts)|(?<=aac)|(?<=flac)|(?<=truehd))2\.0(?![0-9]|\.[0-9]))"),
        QRegularExpression::CaseInsensitiveOption);

    if (hasMatch(kCh71Re, channelSearchText)) {
        channelScore = 200;
        channelLabel = QStringLiteral("7.1");
    } else if (hasMatch(kCh51Re, channelSearchText)) {
        channelScore = 100;
        channelLabel = QStringLiteral("5.1");
    } else if (codecScore > 0 && hasMatch(kCh20Re, channelSearchText)) {
        // Require a detected audio codec for "2.0" to avoid misclassifying software/game "2.0" versions.
        channelScore = 40;
        channelLabel = QStringLiteral("2.0");
    }

    const int totalScore = codecScore + channelScore;
    if (totalScore == 0) {
        return {};
    }

    QStringList parts;
    if (!codecLabel.isEmpty()) {
        parts.append(codecLabel);
    }
    if (!channelLabel.isEmpty()) {
        parts.append(channelLabel);
    }

    return AudioQualityInfo{
        parts.join(QLatin1Char(' ')),
        totalScore,
    };
}

EpisodeInfo ReleaseMetadataParser::parseReleaseGroupAndEpisode(const QString& title) {
    EpisodeInfo info;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return info;
    }

    info.releaseGroup = extractReleaseGroup(trimmed);

    // Strip noise tokens that contain numbers and could otherwise trigger false positives:
    // - Month/year announcements like "10月新番", "2024年10月"
    // - Bit depths, resolutions, codecs, audio channels, file sizes, version strings
    QString cleaned = trimmed;
    static const QRegularExpression kMonthNoiseRe(QStringLiteral(R"((?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?)"));
    cleaned.replace(kMonthNoiseRe, QStringLiteral(" "));

    // 1. SxxExx (and SxxExx-Exx / SxxExx-xx batch ranges)
    static const QRegularExpression kSeasonEpRangeRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9])S(\d{1,2})[\s._-]*E(\d{1,3}(?:\.\d)?)\s*[-~～]\s*E?(\d{1,3}(?:\.\d)?)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kSeasonEpRangeRe.match(cleaned); m.hasMatch()) {
        const int season = m.captured(1).toInt();
        const double startEp = m.captured(2).toDouble();
        const double endEp = m.captured(3).toDouble();
        if (endEp > startEp && endEp <= 500.0) {
            info.seasonNumber = season;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(season, startEp, endEp);
            return info;
        }
    }

    static const QRegularExpression kSeasonEpRe(
        QStringLiteral(R"((?<![A-Za-z0-9])S(\d{1,2})[\s._-]*E(\d{1,3}(?:\.\d)?)(?:v\d)?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kSeasonEpRe.match(cleaned); m.hasMatch()) {
        const int season = m.captured(1).toInt();
        const double ep = m.captured(2).toDouble();
        if (ep <= 500.0) {
            info.seasonNumber = season;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(season, ep);
            return info;
        }
    }

    // Optional standalone season indicator (e.g. "S02" / "Season 2" / "第2季") to attach if episode is found later.
    int detectedSeason = -1;
    static const QRegularExpression kStandaloneSeasonRe(
        QStringLiteral(R"((?:(?<![A-Za-z0-9])(?:Season[\s._-]*|S)(\d{1,2})(?![A-Za-z0-9])|第(\d{1,2})[季期]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kStandaloneSeasonRe.match(cleaned); m.hasMatch()) {
        const QString seasonStr = !m.captured(1).isEmpty() ? m.captured(1) : m.captured(2);
        const int s = seasonStr.toInt();
        if (s >= 1 && s <= 50) {
            detectedSeason = s;
        }
    }

    // 2. Explicit episode ranges & markers:
    // 2a. EP01-12 / EP01~EP12 / 第01-12话 / 第01~12集
    static const QRegularExpression kExplicitRangeRe(
        QStringLiteral(
            R"((?:(?<![A-Za-z0-9])EP[\s._-]*(\d{1,3}(?:\.\d)?)\s*[-~～]\s*(?:EP[\s._-]*)?(\d{1,3}(?:\.\d)?)(?![A-Za-z0-9])|第\s*(\d{1,3}(?:\.\d)?)\s*[-~～]\s*(\d{1,3}(?:\.\d)?)\s*[话話集]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kExplicitRangeRe.match(cleaned); m.hasMatch()) {
        const double startEp = (!m.captured(1).isEmpty() ? m.captured(1) : m.captured(3)).toDouble();
        const double endEp = (!m.captured(2).isEmpty() ? m.captured(2) : m.captured(4)).toDouble();
        if (endEp > startEp && endEp <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, startEp, endEp);
            return info;
        }
    }

    // 2b. 全12话 / 全24集 -> batch 1..N
    static const QRegularExpression kTotalEpisodesRe(QStringLiteral(R"(全\s*(\d{1,3})\s*[话話集])"));
    if (const auto m = kTotalEpisodesRe.match(cleaned); m.hasMatch()) {
        const double endEp = m.captured(1).toDouble();
        if (endEp >= 2.0 && endEp <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = 1.0;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, 1.0, endEp);
            return info;
        }
    }

    // 2c. Bracketed or delimited batch range: [01-12], 【01-24】, - 01-28 合集, 01-12完, 01~12
    static const QRegularExpression kBatchRangeRe(
        QStringLiteral(
            R"((?:(?:\[|【|［)\s*(\d{1,3}(?:\.\d)?)\s*[-~～]\s*(\d{1,3}(?:\.\d)?)(?:\s*(?:完|合集|全集|fin|end|话|話|集))?\s*(?:\]|】|］)|(?:^|[\s_\-/])(\d{1,3}(?:\.\d)?)\s*[-~～]\s*(\d{1,3}(?:\.\d)?)(?=\s*(?:完|合集|全集|fin|end|话|話|集|\[|【|\(|$))))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kBatchRangeRe.match(cleaned); m.hasMatch()) {
        const double startEp = (!m.captured(1).isEmpty() ? m.captured(1) : m.captured(3)).toDouble();
        const double endEp = (!m.captured(2).isEmpty() ? m.captured(2) : m.captured(4)).toDouble();
        if (startEp >= 0.0 && endEp > startEp && endEp <= 200.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, startEp, endEp);
            return info;
        }
    }

    // 2d. Single explicit episode: EP09, EP09v2, Episode 09, 第09话, 第12.5集
    static const QRegularExpression kExplicitSingleRe(
        QStringLiteral(
            R"((?:(?<![A-Za-z0-9])(?:EP|Episode)[\s._-]*(\d{1,3}(?:\.\d)?)(?:v\d)?(?![A-Za-z0-9])|第\s*(\d{1,3}(?:\.\d)?)\s*[话話集]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kExplicitSingleRe.match(cleaned); m.hasMatch()) {
        const double ep = (!m.captured(1).isEmpty() ? m.captured(1) : m.captured(2)).toDouble();
        if (ep <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
            return info;
        }
    }

    // 3. Common CJK fansub patterns:
    // 3a. "- 05", "- 05v2", "- 05.5" followed by space/bracket/end (NOT followed by unit/codec/month)
    static const QRegularExpression kDashEpisodeRe(
        QStringLiteral(
            R"((?:^|\s)[-–—]\s*(\d{1,3}(?:\.\d)?)(?:v\d)?(?=\s*(?:\[|【|［|\(|$|\s)|$)(?!\s*(?:月|年|p|i|bit|fps|k|kb|mb|gb|tb|kbps|hz|话|話|集|-)))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kDashEpisodeRe.match(cleaned); m.hasMatch()) {
        const double ep = m.captured(1).toDouble();
        if (!isLikelyNonEpisodeNumber(ep)) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
            return info;
        }
    }

    // 3b. Bracketed episode: [05], 【05】, [05v2], [05.5], [05话], [05集]
    static const QRegularExpression kBracketEpisodeRe(
        QStringLiteral(
            R"((?:\[|【|［)\s*(\d{1,3}(?:\.\d)?)(?:v\d)?(?:\s*[话話集])?(?!\s*(?:月|年|p|i|bit|fps|k|kb|mb|gb|tb|kbps|hz))\s*(?:\]|】|］))"),
        QRegularExpression::CaseInsensitiveOption);
    auto bracketIt = kBracketEpisodeRe.globalMatch(cleaned);
    while (bracketIt.hasNext()) {
        const auto m = bracketIt.next();
        const double ep = m.captured(1).toDouble();
        if (!isLikelyNonEpisodeNumber(ep)) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
            return info;
        }
    }

    // 4. Specials & Batches without episode numbers:
    static const QRegularExpression kSpecialSpRe(
        QStringLiteral(R"((?<![A-Za-z0-9])SP[\s._-]*(\d{1,2})?(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kOvaOadRe(QStringLiteral(R"((?<![A-Za-z0-9])(OVA|OAD)(?![A-Za-z0-9]))"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kBatchKeywordRe(
        QStringLiteral(R"((?:合集|全集|(?<![A-Za-z0-9])(?:batch|complete(?:\s+series|\s+season)?)(?![A-Za-z0-9])))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kMovieSpecialRe(
        QStringLiteral(R"((?:剧场版|劇場版|(?:\[|【)\s*Movie\s*(?:\]|】)))"),
        QRegularExpression::CaseInsensitiveOption);

    if (const auto m = kOvaOadRe.match(cleaned); m.hasMatch()) {
        info.seasonNumber = detectedSeason;
        info.episodeLabel = m.captured(1).toUpper();
        return info;
    }
    if (const auto m = kSpecialSpRe.match(cleaned); m.hasMatch()) {
        info.seasonNumber = detectedSeason;
        if (!m.captured(1).isEmpty()) {
            const int spNum = m.captured(1).toInt();
            info.episodeLabel = (spNum < 10) ? QStringLiteral("SP0%1").arg(spNum) : QStringLiteral("SP%1").arg(spNum);
        } else {
            info.episodeLabel = QStringLiteral("SP");
        }
        return info;
    }
    if (hasMatch(kBatchKeywordRe, cleaned)) {
        info.seasonNumber = detectedSeason;
        info.isBatch = true;
        info.episodeLabel = (detectedSeason >= 0) ? (formatSeasonPrefix(detectedSeason) + QStringLiteral(" Batch"))
                                                  : QStringLiteral("Batch");
        return info;
    }
    if (hasMatch(kMovieSpecialRe, cleaned)) {
        info.seasonNumber = detectedSeason;
        info.episodeLabel = QStringLiteral("Movie");
        return info;
    }

    if (detectedSeason >= 0) {
        info.seasonNumber = detectedSeason;
    }

    return info;
}

void ReleaseMetadataParser::enrich(TorrentResult& result) {
    const QString title = result.title.trimmed();
    if (title.isEmpty()) {
        if (!result.version.isEmpty() && result.versionSortKey.isEmpty()) {
            result.versionSortKey = buildVersionSortKey(result.version);
        }
        return;
    }

    // 1. Embedded IMDb ID (preserve existing provider-supplied imdbId)
    if (result.imdbId.isEmpty()) {
        static const QRegularExpression kImdbRe(QStringLiteral(R"((?<![A-Za-z0-9])(tt\d{7,10})(?![A-Za-z0-9]))"),
                                                QRegularExpression::CaseInsensitiveOption);
        if (const auto m = kImdbRe.match(title); m.hasMatch()) {
            result.imdbId = m.captured(1).toLower();
        }
    }

    // 2. Video quality
    const VideoQualityInfo video = parseVideoQuality(title);
    if (video.score > 0 && (result.videoQualityScore <= 0 || result.videoQuality.isEmpty())) {
        result.videoQuality = video.label;
        result.videoQualityScore = video.score;
    }
    if (!video.codecTag.isEmpty()) {
        appendUniqueTag(result.extraTags, video.codecTag);
    }

    // 3. Audio quality
    const AudioQualityInfo audio = parseAudioQuality(title);
    if (audio.score > 0 && (result.audioQualityScore <= 0 || result.audioQuality.isEmpty())) {
        result.audioQuality = audio.label;
        result.audioQualityScore = audio.score;
    }

    // 3b. Release group and Episode / Season / Batch info (preserve already-populated fields)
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

    // 4. Version / Edition / Repack / Book format extraction
    QStringList versionParts;

    // 4a. Software/Game semantic version: v1.2.3.4, v1.10, ver 2.0.1
    static const QRegularExpression kSemVerRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(?:v|ver\.?|version[\s._-]+)(\d+(?:\.\d+){1,4}[a-z]?)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kSemVerRe.match(title); m.hasMatch()) {
        appendUniquePart(versionParts, QStringLiteral("v") + m.captured(1));
    }

    // 4b. Build number: Build 12345
    static const QRegularExpression kBuildRe(
        QStringLiteral(R"((?<![A-Za-z0-9])build[\s._#-]*(\d{3,10})(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kBuildRe.match(title); m.hasMatch()) {
        appendUniquePart(versionParts, QStringLiteral("Build ") + m.captured(1));
    }

    // 4c. Book numbered edition: 2nd Edition, 3rd Ed.
    static const QRegularExpression kOrdinalEditionRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(\d+(?:st|nd|rd|th))[\s._-]+(?:edition|ed\.?)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kOrdinalEditionRe.match(title); m.hasMatch()) {
        const QString label = m.captured(1).toLower() + QStringLiteral(" Edition");
        appendUniquePart(versionParts, label);
        appendUniqueTag(result.extraTags, label);
    }

    // 4d. Movie editions
    struct PatternLabel {
        const char* pattern;
        const char* label;
    };

    static constexpr PatternLabel kMovieEditions[] = {
        {R"((?<![A-Za-z0-9])director'?s[\s._-]*cut(?![A-Za-z0-9]))", "Director's Cut"},
        {R"((?<![A-Za-z0-9])extended(?:[\s._-]*(?:cut|edition))?(?![A-Za-z0-9]))", "Extended"},
        {R"((?<![A-Za-z0-9])imax(?![A-Za-z0-9]))", "IMAX"},
        {R"((?<![A-Za-z0-9])unrated(?![A-Za-z0-9]))", "Unrated"},
        {R"((?<![A-Za-z0-9])theatrical(?:[\s._-]*(?:cut|edition))?(?![A-Za-z0-9]))", "Theatrical"},
        {R"((?<![A-Za-z0-9])remastered(?![A-Za-z0-9]))", "Remastered"},
        {R"((?<![A-Za-z0-9])criterion(?:[\s._-]*collection)?(?![A-Za-z0-9]))", "Criterion"},
        {R"((?<![A-Za-z0-9])collector'?s[\s._-]*edition(?![A-Za-z0-9]))", "Collector's Edition"},
        {R"((?<![A-Za-z0-9])open[\s._-]*matte(?![A-Za-z0-9]))", "Open Matte"},
        {R"((?<![A-Za-z0-9])ultimate[\s._-]*(?:edition|cut)(?![A-Za-z0-9]))", "Ultimate Edition"},
        {R"((?<![A-Za-z0-9])3d(?![A-Za-z0-9]))", "3D"},
    };

    for (const auto& entry : kMovieEditions) {
        const QRegularExpression re(QString::fromLatin1(entry.pattern), QRegularExpression::CaseInsensitiveOption);
        if (hasMatch(re, title)) {
            const QString label = QString::fromLatin1(entry.label);
            appendUniquePart(versionParts, label);
            appendUniqueTag(result.extraTags, label);
        }
    }

    // 4e. Game editions, repacks & scene groups
    static constexpr PatternLabel kGameTokens[] = {
        {R"((?<![A-Za-z0-9])(?:goty|game[\s._-]*of[\s._-]*the[\s._-]*year)(?![A-Za-z0-9]))", "GOTY"},
        {R"((?<![A-Za-z0-9])deluxe(?:[\s._-]*edition)?(?![A-Za-z0-9]))", "Deluxe"},
        {R"((?<![A-Za-z0-9])complete[\s._-]*edition(?![A-Za-z0-9]))", "Complete Edition"},
        {R"((?<![A-Za-z0-9])fitgirl(?:[\s._-]*repack)?(?![A-Za-z0-9]))", "FitGirl Repack"},
        {R"((?<![A-Za-z0-9])dodi(?:[\s._-]*repack)?(?![A-Za-z0-9]))", "DODI Repack"},
        {R"((?<![A-Za-z0-9])gog(?![A-Za-z0-9]))", "GOG"},
        {R"((?<![A-Za-z0-9])rune(?![A-Za-z0-9]))", "RUNE"},
        {R"((?<![A-Za-z0-9])codex(?![A-Za-z0-9]))", "CODEX"},
        {R"((?<![A-Za-z0-9])flt(?![A-Za-z0-9]))", "FLT"},
        {R"((?<![A-Za-z0-9])tenoke(?![A-Za-z0-9]))", "TENOKE"},
        {R"((?<![A-Za-z0-9])empress(?![A-Za-z0-9]))", "EMPRESS"},
    };

    for (const auto& entry : kGameTokens) {
        const QRegularExpression re(QString::fromLatin1(entry.pattern), QRegularExpression::CaseInsensitiveOption);
        if (hasMatch(re, title)) {
            const QString label = QString::fromLatin1(entry.label);
            appendUniquePart(versionParts, label);
            appendUniqueTag(result.extraTags, label);
        }
    }

    // 4f. Book formats
    static constexpr PatternLabel kBookFormats[] = {
        {R"((?<![A-Za-z0-9])epub(?![A-Za-z0-9]))", "EPUB"},
        {R"((?<![A-Za-z0-9])pdf(?![A-Za-z0-9]))", "PDF"},
        {R"((?<![A-Za-z0-9])azw3(?![A-Za-z0-9]))", "AZW3"},
        {R"((?<![A-Za-z0-9])mobi(?![A-Za-z0-9]))", "MOBI"},
        {R"((?<![A-Za-z0-9])djvu(?![A-Za-z0-9]))", "DJVU"},
        {R"((?<![A-Za-z0-9])fb2(?![A-Za-z0-9]))", "FB2"},
        {R"((?<![A-Za-z0-9])cbz(?![A-Za-z0-9]))", "CBZ"},
        {R"((?<![A-Za-z0-9])cbr(?![A-Za-z0-9]))", "CBR"},
        {R"((?<![A-Za-z0-9])(?:audiobook|audio[\s._-]*book|m4b)(?![A-Za-z0-9]))", "Audiobook"},
    };

    for (const auto& entry : kBookFormats) {
        const QRegularExpression re(QString::fromLatin1(entry.pattern), QRegularExpression::CaseInsensitiveOption);
        if (hasMatch(re, title)) {
            const QString label = QString::fromLatin1(entry.label);
            appendUniquePart(versionParts, label);
            appendUniqueTag(result.extraTags, label);
        }
    }

    if (result.version.isEmpty() && !versionParts.isEmpty()) {
        result.version = versionParts.join(QLatin1Char(' '));
    }

    if (!result.version.isEmpty() && result.versionSortKey.isEmpty()) {
        result.versionSortKey = buildVersionSortKey(result.version);
    }
}

} // namespace btsearcher

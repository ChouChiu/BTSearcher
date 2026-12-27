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

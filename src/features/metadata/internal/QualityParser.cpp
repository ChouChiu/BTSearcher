// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/internal/QualityParser.h"

#include <QStringList>

#include <re2/re2.h>
#include <string>

namespace btsearcher::detail {
namespace {

bool re2Match(const RE2& re, const std::string& text) {
    return RE2::PartialMatch(text, re);
}

} // namespace

VideoQualityInfo parseVideoQuality(const QString& title) {
    if (title.trimmed().isEmpty()) {
        return {};
    }

    const std::string utf8 = title.toStdString();

    int resolutionScore = 0;
    QString resolutionLabel;

    static const RE2 k4320Re(R"((?i)(?:^|[^A-Za-z0-9])(4320p|8k)(?:$|[^A-Za-z0-9]))");
    static const RE2 k2160Re(R"((?i)(?:^|[^A-Za-z0-9])(2160p|4k|uhd)(?:$|[^A-Za-z0-9]))");
    static const RE2 k1440Re(R"((?i)(?:^|[^A-Za-z0-9])(1440p|2k)(?:$|[^A-Za-z0-9]))");
    static const RE2 k1080Re(R"((?i)(?:^|[^A-Za-z0-9])(1080[pi]|fhd|full[\s._-]*hd)(?:$|[^A-Za-z0-9]))");
    static const RE2 k720Re(R"((?i)(?:^|[^A-Za-z0-9])720[pi](?:$|[^A-Za-z0-9]))");
    static const RE2 kStandaloneHdRe(R"((?i)(?:^|[^A-Za-z0-9-])hd(?:$|[^A-Za-z0-9-]))");
    static const RE2 kAudioHdRe(R"((?i)(?:dts|true)[\s._-]+hd(?:$|[^A-Za-z0-9]))");
    static const RE2 k576Re(R"((?i)(?:^|[^A-Za-z0-9])576[pi](?:$|[^A-Za-z0-9]))");
    static const RE2 k480Re(R"((?i)(?:^|[^A-Za-z0-9])480[pi](?:$|[^A-Za-z0-9]))");
    static const RE2 kSdRe(R"((?i)(?:^|[^A-Za-z0-9])sd(?:$|[^A-Za-z0-9]))");
    static const RE2 kCamRe(R"((?i)(?:^|[^A-Za-z0-9])(hdcam|camrip|cam)(?:$|[^A-Za-z0-9]))");
    static const RE2 kTsRe(R"((?i)(?:^|[^A-Za-z0-9])(hdts|telesync|tsrip|ts)(?:$|[^A-Za-z0-9]))");
    static const RE2 kTcRe(R"((?i)(?:^|[^A-Za-z0-9])(hdtc|telecine|tc)(?:$|[^A-Za-z0-9]))");

    if (re2Match(k4320Re, utf8)) {
        resolutionScore = 5000;
        resolutionLabel = QStringLiteral("4320p");
    } else if (re2Match(k2160Re, utf8)) {
        resolutionScore = 4000;
        resolutionLabel = QStringLiteral("2160p");
    } else if (re2Match(k1440Re, utf8)) {
        resolutionScore = 3000;
        resolutionLabel = QStringLiteral("1440p");
    } else if (re2Match(k1080Re, utf8)) {
        resolutionScore = 2000;
        resolutionLabel = QStringLiteral("1080p");
    } else if (re2Match(k720Re, utf8)) {
        resolutionScore = 1000;
        resolutionLabel = QStringLiteral("720p");
    } else if (re2Match(k576Re, utf8)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("576p");
    } else if (re2Match(k480Re, utf8)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("480p");
    } else if (re2Match(kSdRe, utf8)) {
        resolutionScore = 500;
        resolutionLabel = QStringLiteral("SD");
    } else if (re2Match(kCamRe, utf8)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("CAM");
    } else if (re2Match(kTsRe, utf8)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("TS");
    } else if (re2Match(kTcRe, utf8)) {
        resolutionScore = 100;
        resolutionLabel = QStringLiteral("TC");
    } else if (re2Match(kStandaloneHdRe, utf8) && !re2Match(kAudioHdRe, utf8)) {
        resolutionScore = 1000;
        resolutionLabel = QStringLiteral("720p");
    }

    int sourceScore = 0;
    QString sourceLabel;

    static const RE2 kRemuxRe(R"((?i)(?:^|[^A-Za-z0-9])(bd[\s._-]*remux|remux)(?:$|[^A-Za-z0-9]))");
    static const RE2 kBlurayRe(
        R"((?i)(?:^|[^A-Za-z0-9])(uhd[\s._-]*blu[\s._-]*ray|blu[\s._-]*ray|bdrip|brrip|bdmv|bd25|bd50)(?:$|[^A-Za-z0-9]))");
    static const RE2 kWebDlRe(R"((?i)(?:^|[^A-Za-z0-9])(web[\s._-]*dl|webdl)(?:$|[^A-Za-z0-9]))");
    static const RE2 kWebRipRe(R"((?i)(?:^|[^A-Za-z0-9])(web[\s._-]*rip|webrip)(?:$|[^A-Za-z0-9]))");
    static const RE2 kHdtvRe(R"((?i)(?:^|[^A-Za-z0-9])(hdtvrip|hdtv|pdtv)(?:$|[^A-Za-z0-9]))");
    static const RE2 kDvdRipRe(R"((?i)(?:^|[^A-Za-z0-9])(dvd[\s._-]*rip|dvdrip|dvd5|dvd9)(?:$|[^A-Za-z0-9]))");

    if (re2Match(kRemuxRe, utf8)) {
        sourceScore = 400;
        sourceLabel = QStringLiteral("REMUX");
    } else if (re2Match(kBlurayRe, utf8)) {
        sourceScore = 300;
        sourceLabel = QStringLiteral("BluRay");
    } else if (re2Match(kWebDlRe, utf8)) {
        sourceScore = 240;
        sourceLabel = QStringLiteral("WEB-DL");
    } else if (re2Match(kWebRipRe, utf8)) {
        sourceScore = 200;
        sourceLabel = QStringLiteral("WEBRip");
    } else if (re2Match(kHdtvRe, utf8)) {
        sourceScore = 150;
        sourceLabel = QStringLiteral("HDTV");
    } else if (re2Match(kDvdRipRe, utf8)) {
        sourceScore = 100;
        sourceLabel = QStringLiteral("DVDRip");
    }

    int drScore = 0;
    QString drLabel;

    static const RE2 kDvRe(R"((?i)(?:^|[^A-Za-z0-9])(dolby[\s._-]*vision|dovi|dv)(?:$|[^A-Za-z0-9]))");
    static const RE2 kHdr10PlusRe(R"((?i)(?:^|[^A-Za-z0-9])(hdr10\+|hdr10plus)(?:$|[^A-Za-z0-9]))");
    static const RE2 kHdrRe(R"((?i)(?:^|[^A-Za-z0-9])(hdr10|hdr|hlg)(?:$|[^A-Za-z0-9]))");

    std::string hdrCap;
    if (re2Match(kDvRe, utf8)) {
        drScore = 80;
        drLabel = QStringLiteral("DV");
    } else if (re2Match(kHdr10PlusRe, utf8)) {
        drScore = 60;
        drLabel = QStringLiteral("HDR10+");
    } else if (RE2::PartialMatch(utf8, kHdrRe, &hdrCap)) {
        drScore = 40;
        const QString matched = QString::fromStdString(hdrCap).toUpper();
        drLabel = (matched == QLatin1String("HLG")) ? QStringLiteral("HLG") : matched;
    }

    int codecScore = 0;
    QString codecTag;

    static const RE2 kAv1Re(R"((?i)(?:^|[^A-Za-z0-9])av1(?:$|[^A-Za-z0-9]))");
    static const RE2 kHevcRe(R"((?i)(?:^|[^A-Za-z0-9])(hevc|h\.?265|x265)(?:$|[^A-Za-z0-9]))");
    static const RE2 kAvcRe(R"((?i)(?:^|[^A-Za-z0-9])(h\.?264|x264|avc)(?:$|[^A-Za-z0-9]))");

    if (re2Match(kAv1Re, utf8)) {
        codecScore = 25;
        codecTag = QStringLiteral("AV1");
    } else if (re2Match(kHevcRe, utf8)) {
        codecScore = 20;
        codecTag = QStringLiteral("HEVC");
    } else if (re2Match(kAvcRe, utf8)) {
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

AudioQualityInfo parseAudioQuality(const QString& title) {
    if (title.trimmed().isEmpty()) {
        return {};
    }

    const std::string utf8 = title.toStdString();

    static const RE2 kAtmosRe(R"((?i)(?:^|[^A-Za-z0-9])atmos(?:$|[^A-Za-z0-9]))");
    static const RE2 kTrueHdRe(R"((?i)(?:^|[^A-Za-z0-9])true[\s._-]*hd(?:$|[^A-Za-z0-9]))");
    static const RE2 kDtsXRe(R"((?i)(?:^|[^A-Za-z0-9])dts[\s._:-]*x(?:$|[^A-Za-z0-9]))");
    static const RE2 kDtsHdMaRe(
        R"((?i)(?:^|[^A-Za-z0-9])dts[\s._-]*hd[\s._-]*(?:ma|master[\s._-]*audio)(?:$|[^A-Za-z0-9]))");
    static const RE2 kLosslessRe(R"((?i)(?:^|[^A-Za-z0-9])(flac|alac|lpcm|pcm|dsd|lossless)(?:$|[^A-Za-z0-9]))");
    static const RE2 kDtsHdRe(R"((?i)(?:^|[^A-Za-z0-9])dts[\s._-]*hd(?:$|[^A-Za-z0-9]))");
    static const RE2 kDdpRe(
        R"((?i)(?:^|[^A-Za-z0-9])(ddp|dd\+|e[\s._-]*ac[\s._-]*3|eac3|ec[\s._-]*3|dolby[\s._-]*digital[\s._-]*plus)(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?:$|[^A-Za-z0-9]))");
    static const RE2 kDtsRe(R"((?i)(?:^|[^A-Za-z0-9])dts(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?:$|[^A-Za-z0-9]))");
    static const RE2 kAc3Re(
        R"((?i)(?:^|[^A-Za-z0-9])(ac[\s._-]*3|dd[\s._-]*(?:5\.1|2\.0)|dolby[\s._-]*digital)(?:$|[^A-Za-z0-9]))");
    static const RE2 kAacOpusRe(
        R"((?i)(?:^|[^A-Za-z0-9])(aac|opus|vorbis)(?:[\s._-]*(?:7\.1|5\.1|2\.0))?(?:$|[^A-Za-z0-9]))");
    static const RE2 kMp3320Re(
        R"((?i)(?:^|[^A-Za-z0-9])(?:mp3[\s._-]*320(?:[\s._-]*kbps)?|320[\s._-]*kbps)(?:$|[^A-Za-z0-9]))");
    static const RE2 kMp3Re(R"((?i)(?:^|[^A-Za-z0-9])mp3(?:$|[^A-Za-z0-9]))");

    const bool hasAtmos = re2Match(kAtmosRe, utf8);
    const bool hasTrueHd = re2Match(kTrueHdRe, utf8);
    const bool hasDdp = re2Match(kDdpRe, utf8);

    int codecScore = 0;
    QString codecLabel;
    std::string cap;

    if (hasTrueHd && hasAtmos) {
        codecScore = 5000;
        codecLabel = QStringLiteral("TrueHD Atmos");
    } else if (re2Match(kDtsXRe, utf8)) {
        codecScore = 4800;
        codecLabel = QStringLiteral("DTS:X");
    } else if (hasTrueHd) {
        codecScore = 4500;
        codecLabel = QStringLiteral("TrueHD");
    } else if (re2Match(kDtsHdMaRe, utf8)) {
        codecScore = 4400;
        codecLabel = QStringLiteral("DTS-HD MA");
    } else if (RE2::PartialMatch(utf8, kLosslessRe, &cap)) {
        codecScore = 4000;
        const QString matched = QString::fromStdString(cap).toLower();
        codecLabel = (matched == QLatin1String("lossless")) ? QStringLiteral("Lossless") : matched.toUpper();
    } else if (re2Match(kDtsHdRe, utf8)) {
        codecScore = 3500;
        codecLabel = QStringLiteral("DTS-HD");
    } else if ((hasDdp && hasAtmos) || hasAtmos) {
        codecScore = 3200;
        codecLabel = QStringLiteral("DDP Atmos");
    } else if (hasDdp) {
        codecScore = 2800;
        codecLabel = QStringLiteral("DDP");
    } else if (re2Match(kDtsRe, utf8)) {
        codecScore = 2500;
        codecLabel = QStringLiteral("DTS");
    } else if (re2Match(kAc3Re, utf8)) {
        codecScore = 2000;
        codecLabel = QStringLiteral("AC3");
    } else if (RE2::PartialMatch(utf8, kAacOpusRe, &cap)) {
        codecScore = 1500;
        const QString matched = QString::fromStdString(cap).toLower();
        if (matched == QLatin1String("aac")) {
            codecLabel = QStringLiteral("AAC");
        } else if (matched == QLatin1String("opus")) {
            codecLabel = QStringLiteral("Opus");
        } else {
            codecLabel = QStringLiteral("Vorbis");
        }
    } else if (re2Match(kMp3320Re, utf8)) {
        codecScore = 1200;
        codecLabel = QStringLiteral("MP3 320");
    } else if (re2Match(kMp3Re, utf8)) {
        codecScore = 800;
        codecLabel = QStringLiteral("MP3");
    }

    // Strip version numbers like "v2.0" or "v1.5.1" before scanning channel layouts.
    static const RE2 kVersionStripRe(
        R"((?i)(?:^|[^A-Za-z0-9])(?:v|ver\.?|version[\s._-]+)\d+(?:\.\d+)+[a-z]?(?:$|[^A-Za-z0-9]))");
    std::string channelText = utf8;
    RE2::GlobalReplace(&channelText, kVersionStripRe, " ");

    static const RE2 kCh71Re(
        R"((?i)(?:^|[^A-Za-z0-9]|ddp|dd|ac3|dts|aac|flac|truehd)7\.1(?:$|[^0-9.](?:\.|[^0-9])|[^0-9.]))");
    static const RE2 kCh71EndRe(R"((?i)(?:^|[^A-Za-z0-9]|ddp|dd|ac3|dts|aac|flac|truehd)7\.1$)");
    static const RE2 kCh51Re(R"((?i)(?:^|[^A-Za-z0-9]|ddp|dd|ac3|dts|aac|flac|truehd)5\.1(?:$|[^0-9.]))");
    static const RE2 kCh20Re(R"((?i)(?:^|[^A-Za-z0-9]|ddp|dd|ac3|dts|aac|flac|truehd)2\.0(?:$|[^0-9.]))");

    int channelScore = 0;
    QString channelLabel;

    if (re2Match(kCh71Re, channelText) || re2Match(kCh71EndRe, channelText)) {
        channelScore = 200;
        channelLabel = QStringLiteral("7.1");
    } else if (re2Match(kCh51Re, channelText)) {
        channelScore = 100;
        channelLabel = QStringLiteral("5.1");
    } else if (codecScore > 0 && re2Match(kCh20Re, channelText)) {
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

} // namespace btsearcher::detail

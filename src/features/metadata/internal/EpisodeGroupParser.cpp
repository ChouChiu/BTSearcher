// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/internal/EpisodeGroupParser.h"

#include <QStringList>

#include <re2/re2.h>
#include <re2/stringpiece.h>

#include <cmath>
#include <string>

namespace btsearcher::detail {
namespace {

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

    const std::string utf8 = token.toStdString();

    static const RE2 kNumericOrRangeRe(
        R"((?i)^(?:ep?)?\d{1,4}(?:\.\d)?(?:v\d)?(?:\s*[-~\x{FF5E}]\s*(?:ep?)?\d{1,4}(?:\.\d)?)?(?:[话話集完])?$)");
    if (RE2::FullMatch(utf8, kNumericOrRangeRe)) {
        return true;
    }

    static const RE2 kSeasonMonthRe(R"(^(?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?$)");
    if (RE2::FullMatch(utf8, kSeasonMonthRe)) {
        return true;
    }

    static const RE2 kNonGroupSingleRe(
        R"((?i)^(?:tv版|无修版|無修版|无修|無修|bd版|web版|新番|动画|動畫|动漫|動漫|番剧|番劇|合集|全集|完结|完結|招募|招募翻译|招募翻譯|招募校对|招募后期|简繁|簡繁|简日|簡日|繁日|简中|簡中|繁中|双语|雙語|简日双语|繁日双语|简繁日|简体内嵌|繁体内嵌|内嵌|内封|外挂|chs|cht|jp|jpn|gb|big5|sub|subs|raw|raws|fin|final|batch|complete|repack|remux|proper|uncensored|censored|ova|oad|sp\d*|movie|剧场版|劇場版|4320p|2160p|1440p|1080[pi]|720[pi]|576[pi]|480[pi]|4k|8k|uhd|fhd|hd|sd|bd|bdrip|bdmv|bluray|blu-ray|web|web-dl|webdl|webrip|hdtv|dvdrip|hevc|avc|av1|x265|x264|h\.?265|h\.?264|10bit|8bit|hi10p|hdr|hdr10|hdr10\+|dv|dovi|mp4|mkv|avi|flac|aac|ac3|ddp|dts|opus|ass|srt|srtx\d+|v\d+)$)");
    if (RE2::FullMatch(utf8, kNonGroupSingleRe)) {
        return true;
    }

    static const RE2 kPartTokenRe(R"(([^\s&+/|\x{3001}\x{FF0C},\x{FF0F}]+))");
    re2::StringPiece input(utf8);
    std::string part;
    int partCount = 0;
    bool allNonGroup = true;
    while (RE2::FindAndConsume(&input, kPartTokenRe, &part)) {
        ++partCount;
        if (!RE2::FullMatch(part, kNonGroupSingleRe) && !RE2::FullMatch(part, kSeasonMonthRe) &&
            !RE2::FullMatch(part, kNumericOrRangeRe)) {
            allNonGroup = false;
            break;
        }
    }
    return partCount > 1 && allNonGroup;
}

bool isExcludedTrailingSceneGroup(const QString& candidate) {
    const QString lower = candidate.trimmed().toLower();
    if (lower.size() < 2 || lower.size() > 24) {
        return true;
    }

    const std::string utf8 = lower.toStdString();
    static const RE2 kNumericOrUnitRe(
        R"((?i)^(?:\d+(?:\.\d+)?|v\d+(?:\.\d+)*|\d{3,4}[pi]|\d+bit|\d+fps|ep?\d+|s\d+e\d+)$)");
    if (RE2::FullMatch(utf8, kNumericOrUnitRe)) {
        return true;
    }

    static const RE2 kCodecOrTechRe(
        R"((?i)^(?:dl|rip|web|webdl|webrip|bluray|bdrip|brrip|bdmv|remux|hdtv|dvdrip|hevc|avc|av1|x265|x264|h265|h264|10bit|8bit|hdr|hdr10|dv|dovi|hlg|atmos|truehd|dts|dtshd|ma|flac|aac|ac3|eac3|ddp|dd|opus|mp3|mp4|mkv|avi|repack|proper|internal|extended|unrated|remastered|imax|complete|batch|multi|dual|sub|subs|raw|chs|cht|eng|jpn)$)");
    return RE2::FullMatch(utf8, kCodecOrTechRe);
}

QString formatEpisodeNum(double value) {
    const double rounded = std::round(value);
    if (std::abs(value - rounded) < 1e-6) {
        const int intVal = static_cast<int>(rounded);
        return (intVal < 10) ? QStringLiteral("0%1").arg(intVal) : QString::number(intVal);
    }

    const int whole = static_cast<int>(std::floor(value + 1e-9));
    const int frac = static_cast<int>(std::llround((value - static_cast<double>(whole)) * 10.0));
    const QString wholeStr = (whole < 10) ? QStringLiteral("0%1").arg(whole) : QString::number(whole);
    return QStringLiteral("%1.%2").arg(wholeStr).arg(frac);
}

QString formatSeasonPrefix(int season) {
    return (season < 10) ? QStringLiteral("S0%1").arg(season) : QStringLiteral("S%1").arg(season);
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
    const int intVal = static_cast<int>(std::round(value));
    return std::abs(value - static_cast<double>(intVal)) < 1e-6 &&
           (intVal == 264 || intVal == 265 || intVal == 320 || intVal == 480);
}

bool parseDoubleStrict(const std::string& raw, double& out) {
    if (raw.empty()) {
        return false;
    }
    bool ok = false;
    const double val = QString::fromStdString(raw).toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        return false;
    }
    out = val;
    return true;
}

bool parseIntStrict(const std::string& raw, int& out) {
    if (raw.empty()) {
        return false;
    }
    bool ok = false;
    const int val = QString::fromStdString(raw).toInt(&ok);
    if (!ok) {
        return false;
    }
    out = val;
    return true;
}

QString extractReleaseGroup(const QString& title) {
    static const RE2 kLeadingBracketRe(
        R"(^[\s\x{2605}\x{2606}]*(?:\[([^\[\]]+)\]|\x{3010}([^\x{3010}\x{3011}]+)\x{3011}|\x{FF3B}([^\x{FF3B}\x{FF3D}]+)\x{FF3D}))");

    const std::string utf8 = title.trimmed().toStdString();
    re2::StringPiece remaining(utf8);
    int inspectedBrackets = 0;
    while (!remaining.empty() && inspectedBrackets < 3) {
        std::string c1;
        std::string c2;
        std::string c3;
        if (!RE2::Consume(&remaining, kLeadingBracketRe, &c1, &c2, &c3)) {
            break;
        }
        ++inspectedBrackets;
        const std::string* rawPtr = &c3;
        if (!c1.empty()) {
            rawPtr = &c1;
        } else if (!c2.empty()) {
            rawPtr = &c2;
        }
        const QString cleaned = trimDecorations(QString::fromStdString(*rawPtr));
        if (!cleaned.isEmpty() && !isNonGroupTagToken(cleaned)) {
            return cleaned;
        }
    }

    if (inspectedBrackets > 0) {
        return {};
    }

    std::string trimmedForScene = utf8;
    static const RE2 kTrailingMetaRe(R"((?i)(?:\.(?:mkv|mp4|avi|ts|m2ts|iso)|\s*\[[^\[\]]+\]|\s*\([^()]+\))+$)");
    RE2::Replace(&trimmedForScene, kTrailingMetaRe, "");
    const QString trimmedSceneQ = QString::fromStdString(trimmedForScene).trimmed();
    trimmedForScene = trimmedSceneQ.toStdString();

    static const RE2 kSceneIndicatorRe(
        R"((?i)(?:^|[^A-Za-z0-9])(?:2160p|1080p|720p|480p|4k|uhd|bluray|blu-ray|bdrip|remux|web-dl|webrip|hdtv|x264|x265|hevc|av1|h\.?264|h\.?265|aac|ac3|ddp|dts|truehd|atmos|S\d{1,2}E\d{1,3})(?:$|[^A-Za-z0-9]))");

    if (RE2::PartialMatch(trimmedForScene, kSceneIndicatorRe)) {
        static const RE2 kTrailingGroupRe(R"(^(.*)-([A-Za-z][A-Za-z0-9]{1,23})$)");
        std::string beforeDashStr;
        std::string candidateStr;
        if (RE2::FullMatch(trimmedForScene, kTrailingGroupRe, &beforeDashStr, &candidateStr)) {
            const QString candidate = QString::fromStdString(candidateStr);
            const QString beforeDash = QString::fromStdString(beforeDashStr);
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

EpisodeInfo parseReleaseGroupAndEpisode(const QString& title) {
    EpisodeInfo info;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return info;
    }

    info.releaseGroup = extractReleaseGroup(trimmed);

    std::string cleaned = trimmed.toStdString();
    static const RE2 kMonthNoiseRe(R"((?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?)");
    RE2::GlobalReplace(&cleaned, kMonthNoiseRe, " ");

    std::string c1;
    std::string c2;
    std::string c3;
    std::string c4;

    static const RE2 kSeasonEpRangeRe(
        R"((?i)(?:^|[^A-Za-z0-9])S(\d{1,2})[\s._-]*E(\d{1,3}(?:\.\d)?)\s*[-~\x{FF5E}]\s*E?(\d{1,3}(?:\.\d)?)(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(cleaned, kSeasonEpRangeRe, &c1, &c2, &c3)) {
        int season = 0;
        double startEp = 0.0;
        double endEp = 0.0;
        if (parseIntStrict(c1, season) && parseDoubleStrict(c2, startEp) && parseDoubleStrict(c3, endEp) &&
            endEp > startEp && endEp <= 500.0) {
            info.seasonNumber = season;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(season, startEp, endEp);
            return info;
        }
    }

    static const RE2 kSeasonEpRe(
        R"((?i)(?:^|[^A-Za-z0-9])S(\d{1,2})[\s._-]*E(\d{1,3}(?:\.\d)?)(?:v\d)?(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(cleaned, kSeasonEpRe, &c1, &c2)) {
        int season = 0;
        double ep = 0.0;
        if (parseIntStrict(c1, season) && parseDoubleStrict(c2, ep) && ep <= 500.0) {
            info.seasonNumber = season;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(season, ep);
            return info;
        }
    }

    int detectedSeason = -1;
    static const RE2 kStandaloneSeasonRe(
        R"((?i)(?:(?:^|[^A-Za-z0-9])(?:Season[\s._-]*|S)(\d{1,2})(?:$|[^A-Za-z0-9])|第(\d{1,2})[季期]))");
    if (RE2::PartialMatch(cleaned, kStandaloneSeasonRe, &c1, &c2)) {
        int s = 0;
        if (parseIntStrict(!c1.empty() ? c1 : c2, s) && s >= 1 && s <= 50) {
            detectedSeason = s;
        }
    }

    static const RE2 kExplicitRangeRe(
        R"((?i)(?:(?:^|[^A-Za-z0-9])EP[\s._-]*(\d{1,3}(?:\.\d)?)\s*[-~\x{FF5E}]\s*(?:EP[\s._-]*)?(\d{1,3}(?:\.\d)?)(?:$|[^A-Za-z0-9])|第\s*(\d{1,3}(?:\.\d)?)\s*[-~\x{FF5E}]\s*(\d{1,3}(?:\.\d)?)\s*[话話集]))");
    if (RE2::PartialMatch(cleaned, kExplicitRangeRe, &c1, &c2, &c3, &c4)) {
        double startEp = 0.0;
        double endEp = 0.0;
        if (parseDoubleStrict(!c1.empty() ? c1 : c3, startEp) && parseDoubleStrict(!c2.empty() ? c2 : c4, endEp) &&
            endEp > startEp && endEp <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, startEp, endEp);
            return info;
        }
    }

    static const RE2 kTotalEpisodesRe(R"(全\s*(\d{1,3})\s*[话話集])");
    if (RE2::PartialMatch(cleaned, kTotalEpisodesRe, &c1)) {
        double endEp = 0.0;
        if (parseDoubleStrict(c1, endEp) && endEp >= 2.0 && endEp <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = 1.0;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, 1.0, endEp);
            return info;
        }
    }

    static const RE2 kBatchRangeRe(
        R"((?i)(?:(?:\[|\x{3010}|\x{FF3B})\s*(\d{1,3}(?:\.\d)?)\s*[-~\x{FF5E}]\s*(\d{1,3}(?:\.\d)?)(?:\s*(?:完|合集|全集|fin|end|话|話|集))?\s*(?:\]|\x{3011}|\x{FF3D})|(?:^|[\s_\-/])(\d{1,3}(?:\.\d)?)\s*[-~\x{FF5E}]\s*(\d{1,3}(?:\.\d)?)(?:\s*(?:完|合集|全集|fin|end|话|話|集|\[|\x{3010}|\()|\s*$)))");
    if (RE2::PartialMatch(cleaned, kBatchRangeRe, &c1, &c2, &c3, &c4)) {
        double startEp = 0.0;
        double endEp = 0.0;
        if (parseDoubleStrict(!c1.empty() ? c1 : c3, startEp) && parseDoubleStrict(!c2.empty() ? c2 : c4, endEp) &&
            startEp >= 0.0 && endEp > startEp && endEp <= 200.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = startEp;
            info.episodeEnd = endEp;
            info.isBatch = true;
            info.episodeLabel = formatRangeEpisodeLabel(detectedSeason, startEp, endEp);
            return info;
        }
    }

    static const RE2 kExplicitSingleRe(
        R"((?i)(?:(?:^|[^A-Za-z0-9])(?:EP|Episode)[\s._-]*(\d{1,3}(?:\.\d)?)(?:v\d)?(?:$|[^A-Za-z0-9])|第\s*(\d{1,3}(?:\.\d)?)\s*[话話集]))");
    if (RE2::PartialMatch(cleaned, kExplicitSingleRe, &c1, &c2)) {
        double ep = 0.0;
        if (parseDoubleStrict(!c1.empty() ? c1 : c2, ep) && ep <= 500.0) {
            info.seasonNumber = detectedSeason;
            info.episodeNumber = ep;
            info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
            return info;
        }
    }

    static const RE2 kDashEpisodeRe(R"((?i)(?:^|\s)[-\x{2013}\x{2014}]\s*(\d{1,3}(?:\.\d)?)(?:v\d)?)");
    static const RE2 kAllowedAfterDashRe(R"(^(?:$|\s|\[|\x{3010}|\x{FF3B}|\())");
    static const RE2 kDisallowedAfterDashRe(R"((?i)^\s*(?:月|年|p|i|bit|fps|k|kb|mb|gb|tb|kbps|hz|话|話|集|-))");
    {
        re2::StringPiece submatch[2];
        size_t pos = 0;
        while (pos < cleaned.size() &&
               kDashEpisodeRe.Match(cleaned, pos, cleaned.size(), RE2::UNANCHORED, submatch, 2)) {
            const size_t matchEnd = static_cast<size_t>(submatch[0].data() - cleaned.data()) + submatch[0].size();
            const re2::StringPiece after(cleaned.data() + matchEnd, cleaned.size() - matchEnd);
            double ep = 0.0;
            if (RE2::PartialMatch(after, kAllowedAfterDashRe) && !RE2::PartialMatch(after, kDisallowedAfterDashRe) &&
                parseDoubleStrict(std::string(submatch[1]), ep) && !isLikelyNonEpisodeNumber(ep)) {
                info.seasonNumber = detectedSeason;
                info.episodeNumber = ep;
                info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
                return info;
            }
            pos = matchEnd;
        }
    }

    static const RE2 kBracketEpisodeRe(
        R"((?i)(?:\[|\x{3010}|\x{FF3B})\s*(\d{1,3}(?:\.\d)?)(?:v\d)?(?:\s*[话話集])?\s*(?:\]|\x{3011}|\x{FF3D}))");
    {
        re2::StringPiece input(cleaned);
        while (RE2::FindAndConsume(&input, kBracketEpisodeRe, &c1)) {
            double ep = 0.0;
            if (parseDoubleStrict(c1, ep) && !isLikelyNonEpisodeNumber(ep)) {
                info.seasonNumber = detectedSeason;
                info.episodeNumber = ep;
                info.episodeLabel = formatSingleEpisodeLabel(detectedSeason, ep);
                return info;
            }
        }
    }

    static const RE2 kOvaOadRe(R"((?i)(?:^|[^A-Za-z0-9])(OVA|OAD)(?:$|[^A-Za-z0-9]))");
    static const RE2 kSpecialSpRe(R"((?i)(?:^|[^A-Za-z0-9])SP[\s._-]*(\d{1,2})?(?:$|[^A-Za-z0-9]))");
    static const RE2 kBatchKeywordRe(
        R"((?i)(?:合集|全集|(?:^|[^A-Za-z0-9])(?:batch|complete(?:\s+series|\s+season)?)(?:$|[^A-Za-z0-9])))");
    static const RE2 kMovieSpecialRe(R"((?i)(?:剧场版|劇場版|(?:\[|\x{3010})\s*Movie\s*(?:\]|\x{3011})))");

    if (RE2::PartialMatch(cleaned, kOvaOadRe, &c1)) {
        info.seasonNumber = detectedSeason;
        info.episodeLabel = QString::fromStdString(c1).toUpper();
        return info;
    }
    if (RE2::PartialMatch(cleaned, kSpecialSpRe, &c1)) {
        info.seasonNumber = detectedSeason;
        int spNum = 0;
        if (parseIntStrict(c1, spNum)) {
            info.episodeLabel = (spNum < 10) ? QStringLiteral("SP0%1").arg(spNum) : QStringLiteral("SP%1").arg(spNum);
        } else {
            info.episodeLabel = QStringLiteral("SP");
        }
        return info;
    }
    if (RE2::PartialMatch(cleaned, kBatchKeywordRe)) {
        info.seasonNumber = detectedSeason;
        info.isBatch = true;
        info.episodeLabel = (detectedSeason >= 0) ? (formatSeasonPrefix(detectedSeason) + QStringLiteral(" Batch"))
                                                  : QStringLiteral("Batch");
        return info;
    }
    if (RE2::PartialMatch(cleaned, kMovieSpecialRe)) {
        info.seasonNumber = detectedSeason;
        info.episodeLabel = QStringLiteral("Movie");
        return info;
    }

    if (detectedSeason >= 0) {
        info.seasonNumber = detectedSeason;
    }

    return info;
}

} // namespace btsearcher::detail

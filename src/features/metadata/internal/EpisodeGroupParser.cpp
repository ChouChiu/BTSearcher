// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/internal/EpisodeGroupParser.h"

#include <QRegularExpression>
#include <QStringList>

#include <cmath>

namespace btsearcher::detail {
namespace {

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

    static const QRegularExpression kNumericOrRangeRe(
        QStringLiteral(R"(^(?:ep?)?\d{1,4}(?:\.\d)?(?:v\d)?(?:\s*[-~～]\s*(?:ep?)?\d{1,4}(?:\.\d)?)?(?:[话話集完])?$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (kNumericOrRangeRe.match(token).hasMatch()) {
        return true;
    }

    static const QRegularExpression kSeasonMonthRe(
        QStringLiteral(R"(^(?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?$)"));
    if (kSeasonMonthRe.match(token).hasMatch()) {
        return true;
    }

    static const QRegularExpression kNonGroupSingleRe(
        QStringLiteral(
            R"(^(?:tv版|无修版|無修版|无修|無修|bd版|web版|新番|动画|動畫|动漫|動漫|番剧|番劇|合集|全集|完结|完結|招募|招募翻译|招募翻譯|招募校对|招募后期|简繁|簡繁|简日|簡日|繁日|简中|簡中|繁中|双语|雙語|简日双语|繁日双语|简繁日|简体内嵌|繁体内嵌|内嵌|内封|外挂|chs|cht|jp|jpn|gb|big5|sub|subs|raw|raws|fin|final|batch|complete|repack|remux|proper|uncensored|censored|ova|oad|sp\d*|movie|剧场版|劇場版|4320p|2160p|1440p|1080[pi]|720[pi]|576[pi]|480[pi]|4k|8k|uhd|fhd|hd|sd|bd|bdrip|bdmv|bluray|blu-ray|web|web-dl|webdl|webrip|hdtv|dvdrip|hevc|avc|av1|x265|x264|h\.?265|h\.?264|10bit|8bit|hi10p|hdr|hdr10|hdr10\+|dv|dovi|mp4|mkv|avi|flac|aac|ac3|ddp|dts|opus|ass|srt|srtx\d+|v\d+)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (kNonGroupSingleRe.match(token).hasMatch()) {
        return true;
    }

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

QString extractReleaseGroup(const QString& title) {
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

    if (inspectedBrackets > 0) {
        return {};
    }

    QString trimmedForScene = title.trimmed();
    static const QRegularExpression kTrailingMetaRe(
        QStringLiteral(R"((?:\.(?:mkv|mp4|avi|ts|m2ts|iso)|\s*\[[^\[\]]+\]|\s*\([^()]+\))+$)"),
        QRegularExpression::CaseInsensitiveOption);
    trimmedForScene.remove(kTrailingMetaRe);
    trimmedForScene = trimmedForScene.trimmed();

    static const QRegularExpression kSceneIndicatorRe(
        QStringLiteral(
            R"((?:\b(?:2160p|1080p|720p|480p|4k|uhd|bluray|blu-ray|bdrip|remux|web-dl|webrip|hdtv|x264|x265|hevc|av1|h\.?264|h\.?265|aac|ac3|ddp|dts|truehd|atmos)\b|\bS\d{1,2}E\d{1,3}\b))"),
        QRegularExpression::CaseInsensitiveOption);

    if (kSceneIndicatorRe.match(trimmedForScene).hasMatch()) {
        static const QRegularExpression kTrailingGroupRe(QStringLiteral(R"(-([A-Za-z][A-Za-z0-9]{1,23})$)"));
        if (const auto m = kTrailingGroupRe.match(trimmedForScene); m.hasMatch()) {
            const QString candidate = m.captured(1);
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

EpisodeInfo parseReleaseGroupAndEpisode(const QString& title) {
    EpisodeInfo info;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return info;
    }

    info.releaseGroup = extractReleaseGroup(trimmed);

    QString cleaned = trimmed;
    static const QRegularExpression kMonthNoiseRe(QStringLiteral(R"((?:\d{4}年)?\d{1,2}月(?:新番|番剧|动画|动漫)?)"));
    cleaned.replace(kMonthNoiseRe, QStringLiteral(" "));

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

} // namespace btsearcher::detail

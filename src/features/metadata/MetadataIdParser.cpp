// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataIdParser.h"

#include <QRegularExpression>

namespace btsearcher {
namespace {

QString stripIsbnSeparators(const QString& candidate) {
    QString cleaned;
    cleaned.reserve(candidate.size());
    for (const QChar ch : candidate) {
        if (ch.isDigit()) {
            cleaned.append(ch);
        } else if (ch == QLatin1Char('x') || ch == QLatin1Char('X')) {
            cleaned.append(QLatin1Char('X'));
        } else if (ch == QLatin1Char('-') || ch.isSpace()) {
            continue;
        } else {
            return {};
        }
    }
    return cleaned;
}

bool isValidNormalizedIsbn(const QString& normalized) {
    if (normalized.size() == 13) {
        return MetadataIdParser::isValidIsbn13(normalized);
    }
    if (normalized.size() == 10) {
        return MetadataIdParser::isValidIsbn10(normalized);
    }
    return false;
}

} // namespace

bool MetadataIdParser::isValidIsbn10(const QString& normalizedIsbn) {
    if (normalizedIsbn.size() != 10) {
        return false;
    }

    int sum = 0;
    for (int i = 0; i < 9; ++i) {
        const QChar ch = normalizedIsbn.at(i);
        if (!ch.isDigit()) {
            return false;
        }
        sum += ch.digitValue() * (10 - i);
    }

    const QChar last = normalizedIsbn.at(9);
    if (last == QLatin1Char('X') || last == QLatin1Char('x')) {
        sum += 10;
    } else if (last.isDigit()) {
        sum += last.digitValue();
    } else {
        return false;
    }

    return (sum % 11) == 0;
}

bool MetadataIdParser::isValidIsbn13(const QString& normalizedIsbn) {
    if (normalizedIsbn.size() != 13) {
        return false;
    }
    if (!normalizedIsbn.startsWith(QLatin1String("978")) && !normalizedIsbn.startsWith(QLatin1String("979"))) {
        return false;
    }

    int sum = 0;
    for (int i = 0; i < 13; ++i) {
        const QChar ch = normalizedIsbn.at(i);
        if (!ch.isDigit()) {
            return false;
        }
        const int weight = (i % 2 == 0) ? 1 : 3;
        sum += ch.digitValue() * weight;
    }

    return (sum % 10) == 0;
}

ParsedMetadataId MetadataIdParser::parse(const QString& input) {
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    // 1. IMDb URL: https://www.imdb.com/title/tt0137523/...
    static const QRegularExpression kImdbUrlRe(
        QStringLiteral(R"(https?://(?:[\w-]+\.)?imdb\.com/title/(tt\d{7,10})(?:[/?#][^\s]*)?)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kImdbUrlRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            m.captured(1).toLower(),
            m.captured(0),
        };
    }

    // 2. TMDb URL: https://www.themoviedb.org/movie/550-fight-club or .../tv/1399-...
    static const QRegularExpression kTmdbUrlRe(
        QStringLiteral(R"(https?://(?:www\.)?themoviedb\.org/(movie|tv)/(\d+)(?:-[^\s/?#]*)?(?:[/?#][^\s]*)?)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kTmdbUrlRe.match(trimmed); m.hasMatch()) {
        const bool isTv = m.captured(1).compare(QLatin1String("tv"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie,
            m.captured(2),
            m.captured(0),
        };
    }

    // 3. Steam URL: https://store.steampowered.com/app/1245620/...
    static const QRegularExpression kSteamUrlRe(
        QStringLiteral(R"(https?://(?:store\.steampowered\.com|steamcommunity\.com)/app/(\d+)(?:[/?#][^\s]*)?)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kSteamUrlRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::SteamAppId,
            m.captured(1),
            m.captured(0),
        };
    }

    // 4. Bangumi URL: https://bgm.tv/subject/400602, bangumi.tv/subject/400602, chii.in/subject/400602
    static const QRegularExpression kBangumiUrlRe(
        QStringLiteral(
            R"((?<![A-Za-z0-9.-])(?:https?://)?(?:www\.)?(?:bgm\.tv|bangumi\.tv|chii\.in)/subject/(\d+)(?:[/?#][^\s]*)?)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kBangumiUrlRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Bangumi,
            m.captured(1),
            m.captured(0),
        };
    }

    // 4b. AniList URL: https://anilist.co/anime/154587/... or .../manga/105398/...
    static const QRegularExpression kAniListUrlRe(
        QStringLiteral(R"(https?://(?:www\.)?anilist\.co/(?:anime|manga)/(\d+)(?:[/?#][^\s]*)?)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kAniListUrlRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::AniList,
            m.captured(1),
            m.captured(0),
        };
    }

    // 4c. VNDB URL: https://vndb.org/v17
    static const QRegularExpression kVndbUrlRe(QStringLiteral(R"(https?://(?:www\.)?vndb\.org/(v\d+)(?:[/?#][^\s]*)?)"),
                                               QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kVndbUrlRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Vndb,
            m.captured(1).toLower(),
            m.captured(0),
        };
    }

    // 5. Prefixed IMDb: imdb:tt0137523
    static const QRegularExpression kImdbPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])imdb\s*:\s*(tt\d{7,10})(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kImdbPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            m.captured(1).toLower(),
            m.captured(0),
        };
    }

    // 5. Prefixed TMDb: tmdb:movie:550, tmdb:tv:1399, tmdb:550 (default Movie)
    static const QRegularExpression kTmdbTypedPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])tmdb\s*:\s*(movie|tv)\s*[:/]\s*(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kTmdbTypedPrefixRe.match(trimmed); m.hasMatch()) {
        const bool isTv = m.captured(1).compare(QLatin1String("tv"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie,
            m.captured(2),
            m.captured(0),
        };
    }

    static const QRegularExpression kTmdbDefaultPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])tmdb\s*:\s*(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kTmdbDefaultPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::TmdbMovie,
            m.captured(1),
            m.captured(0),
        };
    }

    // 7. Prefixed Steam: steam:1245620
    static const QRegularExpression kSteamPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])steam(?:appid)?\s*:\s*(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kSteamPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::SteamAppId,
            m.captured(1),
            m.captured(0),
        };
    }

    // 8. Prefixed Bangumi: bgm:400602, bangumi:400602, bgm.tv:400602
    static const QRegularExpression kBangumiPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(?:bgm\.tv|bangumi|bgm)\s*:\s*(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kBangumiPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Bangumi,
            m.captured(1),
            m.captured(0),
        };
    }

    // 8b. Prefixed AniList: anilist:154587, anilist:anime:154587, anilist:manga:105398
    static const QRegularExpression kAniListPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])anilist\s*:\s*(?:(?:anime|manga)\s*[:/]\s*)?(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kAniListPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::AniList,
            m.captured(1),
            m.captured(0),
        };
    }

    // 8c. Prefixed VNDB: vndb:v17, vndb:17
    static const QRegularExpression kVndbPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])vndb\s*:\s*v?(\d+)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kVndbPrefixRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Vndb,
            QStringLiteral("v") + m.captured(1),
            m.captured(0),
        };
    }

    // 9. Prefixed ISBN: isbn:978-0-13-110362-7 / ISBN-13: ... / ISBN 0306406152
    static const QRegularExpression kIsbnPrefixRe(
        QStringLiteral(R"((?<![A-Za-z0-9])isbn(?:-?1[03])?\s*[:#]?\s*([0-9][0-9\-\s]{8,20}[0-9Xx])(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kIsbnPrefixRe.match(trimmed); m.hasMatch()) {
        const QString normalized = stripIsbnSeparators(m.captured(1));
        if (isValidNormalizedIsbn(normalized)) {
            return ParsedMetadataId{
                MetadataIdType::Isbn,
                normalized,
                m.captured(0),
            };
        }
    }

    // 8. Bare IMDb ID: tt0137523
    static const QRegularExpression kImdbBareRe(QStringLiteral(R"((?<![A-Za-z0-9])(tt\d{7,10})(?![A-Za-z0-9]))"),
                                                QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kImdbBareRe.match(trimmed); m.hasMatch()) {
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            m.captured(1).toLower(),
            m.captured(1),
        };
    }

    // 9. Standalone ISBN-10 or ISBN-13 (digits/hyphens/spaces/trailing X) with valid checksum
    if (const QString normalizedWhole = stripIsbnSeparators(trimmed); isValidNormalizedIsbn(normalizedWhole)) {
        return ParsedMetadataId{
            MetadataIdType::Isbn,
            normalizedWhole,
            trimmed,
        };
    }

    // 10. Embedded ISBN-13 starting with 978- / 979- with valid checksum
    static const QRegularExpression kIsbn13EmbeddedRe(
        QStringLiteral(R"((?<![0-9])(97[89](?:[-\s]?[0-9]){10})(?![0-9]))"));
    if (const auto m = kIsbn13EmbeddedRe.match(trimmed); m.hasMatch()) {
        const QString normalized = stripIsbnSeparators(m.captured(1));
        if (isValidIsbn13(normalized)) {
            return ParsedMetadataId{
                MetadataIdType::Isbn,
                normalized,
                m.captured(1),
            };
        }
    }

    return {};
}

QString MetadataIdParser::badgeText(MetadataIdType type) {
    switch (type) {
    case MetadataIdType::Imdb:
        return QStringLiteral("IMDb");
    case MetadataIdType::TmdbMovie:
        return QStringLiteral("TMDb Movie");
    case MetadataIdType::TmdbTv:
        return QStringLiteral("TMDb TV");
    case MetadataIdType::Isbn:
        return QStringLiteral("ISBN");
    case MetadataIdType::SteamAppId:
        return QStringLiteral("Steam");
    case MetadataIdType::Bangumi:
        return QStringLiteral("Bangumi");
    case MetadataIdType::AniList:
        return QStringLiteral("AniList");
    case MetadataIdType::Vndb:
        return QStringLiteral("VNDB");
    case MetadataIdType::None:
        break;
    }
    return {};
}

} // namespace btsearcher

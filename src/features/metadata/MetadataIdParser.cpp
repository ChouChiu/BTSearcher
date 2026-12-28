// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataIdParser.h"

#include <re2/re2.h>

#include <string>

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

MetadataMediaKind mediaKindFromDoubanSegment(const QString& segment) {
    const QString lower = segment.trimmed().toLower();
    if (lower == QLatin1String("book")) {
        return MetadataMediaKind::Book;
    }
    if (lower == QLatin1String("music")) {
        return MetadataMediaKind::Music;
    }
    if (lower == QLatin1String("tv")) {
        return MetadataMediaKind::TvSeries;
    }
    if (lower == QLatin1String("movie")) {
        return MetadataMediaKind::Movie;
    }
    return MetadataMediaKind::Unknown;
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

ParsedMetadataId MetadataIdParser::parse(const QString& input, Category categoryHint) {
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    const std::string utf8 = trimmed.toStdString();
    std::string raw;
    std::string cap1;
    std::string cap2;
    std::string cap3;

    // 1. URLs
    static const RE2 kImdbUrlRe(R"((?i)(https?://(?:[\w-]+\.)?imdb\.com/title/(tt\d{7,10})(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kImdbUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            QString::fromStdString(cap1).toLower(),
            QString::fromStdString(raw),
        };
    }

    static const RE2 kTmdbUrlRe(
        R"((?i)(https?://(?:www\.)?themoviedb\.org/(movie|tv)/(\d+)(?:-[^\s/?#]*)?(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kTmdbUrlRe, &raw, &cap1, &cap2)) {
        const bool isTv = QString::fromStdString(cap1).compare(QLatin1String("tv"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie,
            QString::fromStdString(cap2),
            QString::fromStdString(raw),
            isTv ? MetadataMediaKind::TvSeries : MetadataMediaKind::Movie,
        };
    }

    static const RE2 kSteamUrlRe(
        R"((?i)(https?://(?:store\.steampowered\.com|steamcommunity\.com)/app/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kSteamUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::SteamAppId,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Game,
        };
    }

    static const RE2 kBangumiUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:www\.)?(?:bgm\.tv|bangumi\.tv|chii\.in)/subject/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kBangumiUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Bangumi,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Anime,
        };
    }

    static const RE2 kAniListUrlRe(R"((?i)(https?://(?:www\.)?anilist\.co/(anime|manga)/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kAniListUrlRe, &raw, &cap1, &cap2)) {
        const bool isManga = QString::fromStdString(cap1).compare(QLatin1String("manga"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            MetadataIdType::AniList,
            QString::fromStdString(cap2),
            QString::fromStdString(raw),
            isManga ? MetadataMediaKind::Book : MetadataMediaKind::Anime,
        };
    }

    static const RE2 kVndbUrlRe(R"((?i)(https?://(?:www\.)?vndb\.org/(v\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kVndbUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Vndb,
            QString::fromStdString(cap1).toLower(),
            QString::fromStdString(raw),
            MetadataMediaKind::Game,
        };
    }

    static const RE2 kDoubanTypedUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:(movie|book|music)\.douban\.com/subject|m\.douban\.com/(movie|book|music)/subject)/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kDoubanTypedUrlRe, &raw, &cap1, &cap2, &cap3)) {
        const QString kindSeg = !cap1.empty() ? QString::fromStdString(cap1) : QString::fromStdString(cap2);
        return ParsedMetadataId{
            MetadataIdType::Douban,
            QString::fromStdString(cap3),
            QString::fromStdString(raw),
            mediaKindFromDoubanSegment(kindSeg),
        };
    }

    static const RE2 kDoubanGenericUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:www\.)?douban\.com/subject/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kDoubanGenericUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Douban,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Unknown,
        };
    }

    static const RE2 kTvMazeUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:www\.)?tvmaze\.com/shows/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kTvMazeUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::TvMaze,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::TvSeries,
        };
    }

    static const RE2 kDeezerUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:www\.)?deezer\.com/(?:[a-z]{2}/)?(album|track)/(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kDeezerUrlRe, &raw, &cap1, &cap2)) {
        const QString kind = QString::fromStdString(cap1).toLower();
        return ParsedMetadataId{
            MetadataIdType::Deezer,
            kind + QLatin1Char(':') + QString::fromStdString(cap2),
            QString::fromStdString(raw),
            MetadataMediaKind::Music,
        };
    }

    static const RE2 kAppleMusicUrlRe(
        R"((?i)(?:^|[^A-Za-z0-9.-])((?:https?://)?(?:music|itunes)\.apple\.com/(?:[a-z]{2}/)?album/(?:[^/\s?#]+/)?(?:id)?(\d+)(?:[/?#][^\s]*)?))");
    if (RE2::PartialMatch(utf8, kAppleMusicUrlRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Itunes,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Music,
        };
    }

    // 2. Prefixed IDs
    static const RE2 kImdbPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(imdb\s*:\s*(tt\d{7,10}))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kImdbPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            QString::fromStdString(cap1).toLower(),
            QString::fromStdString(raw),
        };
    }

    static const RE2 kTmdbTypedPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(tmdb\s*:\s*(movie|tv)\s*[:/]\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kTmdbTypedPrefixRe, &raw, &cap1, &cap2)) {
        const bool isTv = QString::fromStdString(cap1).compare(QLatin1String("tv"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie,
            QString::fromStdString(cap2),
            QString::fromStdString(raw),
            isTv ? MetadataMediaKind::TvSeries : MetadataMediaKind::Movie,
        };
    }

    static const RE2 kTmdbDefaultPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(tmdb\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kTmdbDefaultPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::TmdbMovie,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Movie,
        };
    }

    static const RE2 kSteamPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(steam(?:appid)?\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kSteamPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::SteamAppId,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Game,
        };
    }

    static const RE2 kBangumiPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])((?:bgm\.tv|bangumi|bgm)\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kBangumiPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Bangumi,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Anime,
        };
    }

    static const RE2 kAniListPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(anilist\s*:\s*(?:(anime|manga)\s*[:/]\s*)?(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kAniListPrefixRe, &raw, &cap1, &cap2)) {
        const bool isManga = QString::fromStdString(cap1).compare(QLatin1String("manga"), Qt::CaseInsensitive) == 0;
        return ParsedMetadataId{
            MetadataIdType::AniList,
            QString::fromStdString(cap2),
            QString::fromStdString(raw),
            isManga ? MetadataMediaKind::Book : MetadataMediaKind::Anime,
        };
    }

    static const RE2 kVndbPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(vndb\s*:\s*v?(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kVndbPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Vndb,
            QStringLiteral("v") + QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Game,
        };
    }

    static const RE2 kDoubanTypedPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(douban\s*:\s*(movie|tv|book|music)\s*[:/]\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kDoubanTypedPrefixRe, &raw, &cap1, &cap2)) {
        return ParsedMetadataId{
            MetadataIdType::Douban,
            QString::fromStdString(cap2),
            QString::fromStdString(raw),
            mediaKindFromDoubanSegment(QString::fromStdString(cap1)),
        };
    }

    static const RE2 kDoubanDefaultPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(douban\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kDoubanDefaultPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Douban,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Unknown,
        };
    }

    static const RE2 kTvMazePrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(tvmaze\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kTvMazePrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::TvMaze,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::TvSeries,
        };
    }

    static const RE2 kDeezerTypedPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(deezer\s*:\s*(album|track)\s*[:/]\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kDeezerTypedPrefixRe, &raw, &cap1, &cap2)) {
        return ParsedMetadataId{
            MetadataIdType::Deezer,
            QString::fromStdString(cap1).toLower() + QLatin1Char(':') + QString::fromStdString(cap2),
            QString::fromStdString(raw),
            MetadataMediaKind::Music,
        };
    }

    static const RE2 kDeezerDefaultPrefixRe(R"((?i)(?:^|[^A-Za-z0-9])(deezer\s*:\s*(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kDeezerDefaultPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Deezer,
            QStringLiteral("album:") + QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Music,
        };
    }

    static const RE2 kItunesPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])((?:itunes|applemusic)\s*:\s*(?:album\s*[:/]\s*)?(?:id)?(\d+))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kItunesPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::Itunes,
            QString::fromStdString(cap1),
            QString::fromStdString(raw),
            MetadataMediaKind::Music,
        };
    }

    static const RE2 kMusicQueryPrefixRe(R"((?i)^music\s*:\s*(.+)$)");
    if (RE2::FullMatch(utf8, kMusicQueryPrefixRe, &cap1)) {
        const QString queryTerm = QString::fromStdString(cap1).trimmed();
        if (!queryTerm.isEmpty()) {
            return ParsedMetadataId{
                MetadataIdType::MusicQuery,
                queryTerm,
                trimmed,
                MetadataMediaKind::Music,
            };
        }
    }

    static const RE2 kOpenLibraryUrlRe(R"((?i)openlibrary\.org/works/(OL\d+[A-Z]))");
    if (RE2::PartialMatch(utf8, kOpenLibraryUrlRe, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::OpenLibrary,
            QString::fromStdString(cap1).toUpper(),
            trimmed,
            MetadataMediaKind::Book,
        };
    }

    static const RE2 kOpenLibraryPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(openlibrary\s*[:#]\s*(OL\d+[A-Z]))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kOpenLibraryPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::OpenLibrary,
            QString::fromStdString(cap1).toUpper(),
            QString::fromStdString(raw),
            MetadataMediaKind::Book,
        };
    }

    static const RE2 kMangaDexUrlRe(
        R"((?i)mangadex\.org/title/([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}))");
    if (RE2::PartialMatch(utf8, kMangaDexUrlRe, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::MangaDex,
            QString::fromStdString(cap1).toLower(),
            trimmed,
            MetadataMediaKind::Anime,
        };
    }

    static const RE2 kMangaDexPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(mangadex\s*[:#]\s*([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kMangaDexPrefixRe, &raw, &cap1)) {
        return ParsedMetadataId{
            MetadataIdType::MangaDex,
            QString::fromStdString(cap1).toLower(),
            QString::fromStdString(raw),
            MetadataMediaKind::Anime,
        };
    }

    static const RE2 kIsbnPrefixRe(
        R"((?i)(?:^|[^A-Za-z0-9])(isbn(?:-?1[03])?\s*[:#]?\s*([0-9][0-9\-\s]{8,20}[0-9Xx]))(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kIsbnPrefixRe, &raw, &cap1)) {
        const QString normalized = stripIsbnSeparators(QString::fromStdString(cap1));
        if (isValidNormalizedIsbn(normalized)) {
            return ParsedMetadataId{
                MetadataIdType::Isbn,
                normalized,
                QString::fromStdString(raw),
                MetadataMediaKind::Book,
            };
        }
    }

    // 3. Bare IDs
    static const RE2 kImdbBareRe(R"((?i)(?:^|[^A-Za-z0-9])(tt\d{7,10})(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kImdbBareRe, &cap1)) {
        const QString matched = QString::fromStdString(cap1);
        return ParsedMetadataId{
            MetadataIdType::Imdb,
            matched.toLower(),
            matched,
        };
    }

    if (const QString normalizedWhole = stripIsbnSeparators(trimmed); isValidNormalizedIsbn(normalizedWhole)) {
        return ParsedMetadataId{
            MetadataIdType::Isbn,
            normalizedWhole,
            trimmed,
            MetadataMediaKind::Book,
        };
    }

    static const RE2 kIsbn13EmbeddedRe(R"((?:^|[^0-9])(97[89](?:[-\s]?[0-9]){10})(?:$|[^0-9]))");
    if (RE2::PartialMatch(utf8, kIsbn13EmbeddedRe, &cap1)) {
        const QString rawIsbn = QString::fromStdString(cap1);
        const QString normalized = stripIsbnSeparators(rawIsbn);
        if (isValidIsbn13(normalized)) {
            return ParsedMetadataId{
                MetadataIdType::Isbn,
                normalized,
                rawIsbn,
                MetadataMediaKind::Book,
            };
        }
    }

    static const RE2 kBareDigitsRe(R"(^(\d{5,9})$)");
    if (RE2::FullMatch(utf8, kBareDigitsRe, &cap1)) {
        const QString digits = QString::fromStdString(cap1);
        switch (categoryHint) {
        case Category::Anime:
        case Category::Comics:
            return ParsedMetadataId{MetadataIdType::Bangumi, digits, trimmed, MetadataMediaKind::Anime};
        case Category::Games:
            return ParsedMetadataId{MetadataIdType::SteamAppId, digits, trimmed, MetadataMediaKind::Game};
        case Category::Movies:
            return ParsedMetadataId{MetadataIdType::TmdbMovie, digits, trimmed, MetadataMediaKind::Movie};
        case Category::TV:
            return ParsedMetadataId{MetadataIdType::TmdbTv, digits, trimmed, MetadataMediaKind::TvSeries};
        case Category::All:
            if (digits.size() <= 6) {
                return ParsedMetadataId{MetadataIdType::Bangumi, digits, trimmed, MetadataMediaKind::Anime};
            }
            break;
        default:
            break;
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
    case MetadataIdType::Douban:
        return QStringLiteral("Douban");
    case MetadataIdType::TvMaze:
        return QStringLiteral("TVMaze");
    case MetadataIdType::Deezer:
        return QStringLiteral("Deezer");
    case MetadataIdType::Itunes:
        return QStringLiteral("Apple Music");
    case MetadataIdType::MusicQuery:
        return QStringLiteral("Music");
    case MetadataIdType::OpenLibrary:
        return QStringLiteral("Open Library");
    case MetadataIdType::MangaDex:
        return QStringLiteral("MangaDex");
    case MetadataIdType::None:
        break;
    }
    return {};
}

} // namespace btsearcher

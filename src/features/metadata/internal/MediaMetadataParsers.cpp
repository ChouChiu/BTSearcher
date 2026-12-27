// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataJsonParsers.h"
#include "features/metadata/internal/MetadataParserCommon.h"

#include <QStringList>

#include <algorithm>
#include <string>
#include <string_view>

namespace btsearcher {
namespace {

using detail::extractYearFromText;
using detail::jsonTrimmedString;
using detail::parseJsonObject;
using detail::stripMetadataMarkup;
using nlohmann::json;

constexpr const char* kTmdbImageBase = "https://image.tmdb.org/t/p/w500";
constexpr int kMaxWikidataAliases = 12;

QString normalizePosterPath(const QString& posterPath) {
    QString trimmed = posterPath.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return QString::fromLatin1(kTmdbImageBase) + trimmed;
    }
    return QString::fromLatin1(kTmdbImageBase) + QLatin1Char('/') + trimmed;
}

QString cleanOmdbField(const QString& value) {
    QString trimmed = value.trimmed();
    if (trimmed.compare(QLatin1String("N/A"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    return trimmed;
}

void populateTmdbCommonFields(const json& obj, bool isTv, MetadataInfo& info) {
    const std::string_view titleKey = isTv ? "name" : "title";
    const std::string_view origTitleKey = isTv ? "original_name" : "original_title";
    const std::string_view dateKey = isTv ? "first_air_date" : "release_date";

    info.mediaKind = isTv ? MetadataMediaKind::TvSeries : MetadataMediaKind::Movie;
    info.title = jsonTrimmedString(obj, titleKey);
    info.originalTitle = jsonTrimmedString(obj, origTitleKey);
    info.year = extractYearFromText(jsonTrimmedString(obj, dateKey));

    const double vote = jsonDouble(obj, "vote_average", -1.0);
    if (vote > 0.0) {
        info.rating = vote;
    }

    info.posterUrl = normalizePosterPath(jsonTrimmedString(obj, "poster_path"));
    info.overview = jsonTrimmedString(obj, "overview");

    if (obj.contains("genres") && obj["genres"].is_array()) {
        for (const auto& genreVal : obj["genres"]) {
            if (genreVal.is_object()) {
                const QString name = jsonTrimmedString(genreVal, "name");
                if (!name.isEmpty()) {
                    info.genres.append(name);
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    appendUniqueCaseInsensitive(info.searchAliases, info.originalTitle);
}

QString sparqlBindingValue(const json& binding, std::string_view key) {
    if (!binding.is_object()) {
        return {};
    }
    const auto it = binding.find(key);
    if (it == binding.end() || !it->is_object()) {
        return {};
    }
    return jsonTrimmedString(*it, "value");
}

QString firstNonEmpty(std::initializer_list<QString> candidates) {
    for (const QString& candidate : candidates) {
        if (!candidate.trimmed().isEmpty()) {
            return candidate.trimmed();
        }
    }
    return {};
}

QString stripHyphensAndSpaces(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        if (ch != QLatin1Char('-') && !ch.isSpace()) {
            out.append(ch);
        }
    }
    return out;
}

} // namespace

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbMovieJson(const QByteArray& raw,
                                                                             const QString& fallbackTmdbId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = jsonTrimmedString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "TMDb movie API returned an error.")
                                             : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbMovie;

    const qint64 numericId = jsonInt64(obj, "id", 0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId = jsonTrimmedString(obj, "imdb_id").toLower();
    if (imdbId.isEmpty() && obj.contains("external_ids") && obj["external_ids"].is_object()) {
        imdbId = jsonTrimmedString(obj["external_ids"], "imdb_id").toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, false, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "TMDb movie response is missing both title and ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbTvJson(const QByteArray& raw,
                                                                          const QString& fallbackTmdbId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = jsonTrimmedString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "TMDb TV API returned an error.")
                                             : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbTv;

    const qint64 numericId = jsonInt64(obj, "id", 0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId;
    if (obj.contains("external_ids") && obj["external_ids"].is_object()) {
        imdbId = jsonTrimmedString(obj["external_ids"], "imdb_id").toLower();
    }
    if (imdbId.isEmpty()) {
        imdbId = jsonTrimmedString(obj, "imdb_id").toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, true, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "TMDb TV response is missing both name and ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbFindJson(const QByteArray& raw,
                                                                            const QString& imdbId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = jsonTrimmedString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "TMDb find API returned an error.")
                                             : msg);
    }

    const json* matched = nullptr;
    bool isTv = false;
    if (obj.contains("movie_results") && obj["movie_results"].is_array() && !obj["movie_results"].empty() &&
        obj["movie_results"][0].is_object()) {
        matched = &obj["movie_results"][0];
        isTv = false;
    } else if (obj.contains("tv_results") && obj["tv_results"].is_array() && !obj["tv_results"].empty() &&
               obj["tv_results"][0].is_object()) {
        matched = &obj["tv_results"][0];
        isTv = true;
    } else {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "No matching TMDb movie or TV series was found."));
    }

    MetadataInfo info;
    const QString normalizedImdb = imdbId.trimmed().toLower();
    const qint64 numericId = jsonInt64(*matched, "id", 0);
    if (numericId > 0) {
        info.tmdbId = QString::number(numericId);
    }
    info.imdbId = normalizedImdb;

    if (!normalizedImdb.isEmpty()) {
        info.idType = MetadataIdType::Imdb;
        info.idValue = normalizedImdb;
    } else {
        info.idType = isTv ? MetadataIdType::TmdbTv : MetadataIdType::TmdbMovie;
        info.idValue = info.tmdbId;
    }

    populateTmdbCommonFields(*matched, isTv, info);
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseOmdbJson(const QByteArray& raw,
                                                                        const QString& fallbackImdbId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (jsonTrimmedString(obj, "Response").compare(QLatin1String("False"), Qt::CaseInsensitive) == 0) {
        const QString err = jsonTrimmedString(obj, "Error");
        return std::unexpected(err.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "OMDb did not find a matching title.")
                                             : err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = cleanOmdbField(jsonTrimmedString(obj, "imdbID")).toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = fallbackImdbId.trimmed().toLower();
    }
    info.idValue = info.imdbId;

    const QString typeStr = cleanOmdbField(jsonTrimmedString(obj, "Type")).toLower();
    if (typeStr == QLatin1String("series") || typeStr == QLatin1String("episode")) {
        info.mediaKind = MetadataMediaKind::TvSeries;
    } else if (typeStr == QLatin1String("movie")) {
        info.mediaKind = MetadataMediaKind::Movie;
    } else if (typeStr == QLatin1String("game")) {
        info.mediaKind = MetadataMediaKind::Game;
    }

    info.title = cleanOmdbField(jsonTrimmedString(obj, "Title"));
    info.year = extractYearFromText(cleanOmdbField(jsonTrimmedString(obj, "Year")));

    const QString ratingStr = cleanOmdbField(jsonTrimmedString(obj, "imdbRating"));
    if (!ratingStr.isEmpty()) {
        bool ok = false;
        const double parsedRating = ratingStr.toDouble(&ok);
        if (ok && parsedRating >= 0.0) {
            info.rating = parsedRating;
        }
    }

    info.posterUrl = cleanOmdbField(jsonTrimmedString(obj, "Poster"));
    info.overview = cleanOmdbField(jsonTrimmedString(obj, "Plot"));

    const QString genreStr = cleanOmdbField(jsonTrimmedString(obj, "Genre"));
    if (!genreStr.isEmpty()) {
        for (const QString& part : genreStr.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) {
                info.genres.append(trimmed);
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, info.title);

    if (info.title.isEmpty() && info.imdbId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "OMDb response is missing both title and IMDb ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseImdbSuggestionJson(const QByteArray& raw,
                                                                                  const QString& imdbId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (!obj.contains("d") || !obj["d"].is_array() || obj["d"].empty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "IMDb suggestion response contains no results."));
    }

    const QString targetId = imdbId.trimmed().toLower();
    const json* chosen = nullptr;
    for (const auto& item : obj["d"]) {
        if (!item.is_object()) {
            continue;
        }
        const QString itemId = jsonTrimmedString(item, "id").toLower();
        if (!targetId.isEmpty() && itemId == targetId) {
            chosen = &item;
            break;
        }
        if (chosen == nullptr && !jsonTrimmedString(item, "l").isEmpty()) {
            chosen = &item;
        }
    }

    if (chosen == nullptr) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "IMDb suggestion response has no usable entry."));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = jsonTrimmedString(*chosen, "id").toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = targetId;
    }
    info.idValue = info.imdbId;

    const QString qid = jsonTrimmedString(*chosen, "qid").toLower();
    const QString qLabel = jsonTrimmedString(*chosen, "q").toLower();
    if (qid.contains(QLatin1String("tv")) || qLabel.contains(QLatin1String("tv"))) {
        info.mediaKind = MetadataMediaKind::TvSeries;
    } else if (qid == QLatin1String("movie") || qLabel == QLatin1String("feature")) {
        info.mediaKind = MetadataMediaKind::Movie;
    }

    info.title = jsonTrimmedString(*chosen, "l");
    info.year = jsonInt(*chosen, "y", 0);
    if (chosen->contains("i") && (*chosen)["i"].is_object()) {
        info.posterUrl = jsonTrimmedString((*chosen)["i"], "imageUrl");
    }
    info.overview = jsonTrimmedString(*chosen, "s");
    appendUniqueCaseInsensitive(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "IMDb suggestion entry is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTvMazeShowJson(const QByteArray& raw,
                                                                              const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (!obj.contains("name") && !obj.contains("id")) {
        const QString msg = jsonTrimmedString(obj, "message");
        return std::unexpected(
            msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver", "TVMaze show was not found.")
                          : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TvMaze;
    info.mediaKind = MetadataMediaKind::TvSeries;

    const qint64 numericId = jsonInt64(obj, "id", 0);
    info.tvmazeId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.tvmazeId;

    info.title = jsonTrimmedString(obj, "name");
    info.originalTitle = info.title;
    info.year = extractYearFromText(jsonTrimmedString(obj, "premiered"));

    if (obj.contains("externals") && obj["externals"].is_object()) {
        const QString imdb = jsonTrimmedString(obj["externals"], "imdb").toLower();
        if (imdb.startsWith(QLatin1String("tt"))) {
            info.imdbId = imdb;
        }
    }

    if (obj.contains("rating") && obj["rating"].is_object()) {
        const double avg = jsonDouble(obj["rating"], "average", -1.0);
        if (avg > 0.0) {
            info.rating = std::clamp(avg, 0.0, 10.0);
        }
    }

    if (obj.contains("image") && obj["image"].is_object()) {
        info.posterUrl = jsonTrimmedString(obj["image"], "medium");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(obj["image"], "original");
        }
    }

    if (obj.contains("genres") && obj["genres"].is_array()) {
        for (const auto& genreVal : obj["genres"]) {
            const QString genre = jsonString(genreVal).trimmed();
            if (!genre.isEmpty()) {
                appendUniqueCaseInsensitive(info.genres, genre);
            }
        }
    }

    info.overview = stripMetadataMarkup(jsonTrimmedString(obj, "summary"));
    appendUniqueCaseInsensitive(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "TVMaze show response is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseWikidataSparqlJson(const QByteArray& raw,
                                                                                  MetadataIdType requestedType,
                                                                                  const QString& requestedId,
                                                                                  MetadataMediaKind mediaKindHint) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (!root.contains("results") || !root["results"].is_object() || !root["results"].contains("bindings") ||
        !root["results"]["bindings"].is_array() || root["results"]["bindings"].empty() ||
        !root["results"]["bindings"][0].is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "No matching Wikidata entry was found for this ID."));
    }

    const json& binding = root["results"]["bindings"][0];
    const QString trimmedReqId = requestedId.trimmed();

    MetadataInfo info;
    info.idType = requestedType;
    info.idValue = trimmedReqId;

    QString imdb =
        firstNonEmpty({sparqlBindingValue(binding, "imdbId"), sparqlBindingValue(binding, "imdb")}).toLower();
    if (imdb.startsWith(QLatin1String("tt"))) {
        info.imdbId = std::move(imdb);
    }

    const QString tmdbMovie =
        firstNonEmpty({sparqlBindingValue(binding, "tmdbMovieId"), sparqlBindingValue(binding, "tmdbMovie")});
    const QString tmdbTv =
        firstNonEmpty({sparqlBindingValue(binding, "tmdbTvId"), sparqlBindingValue(binding, "tmdbTv")});
    const QString doubanFilm =
        firstNonEmpty({sparqlBindingValue(binding, "doubanFilmId"), sparqlBindingValue(binding, "doubanFilm")});
    const QString doubanBook =
        firstNonEmpty({sparqlBindingValue(binding, "doubanBookId"), sparqlBindingValue(binding, "doubanBook")});
    const QString isbn13 = stripHyphensAndSpaces(
        firstNonEmpty({sparqlBindingValue(binding, "isbn13Val"), sparqlBindingValue(binding, "isbn13")}));

    if (requestedType == MetadataIdType::TmdbTv) {
        info.tmdbId = !tmdbTv.isEmpty() ? tmdbTv : trimmedReqId;
    } else if (requestedType == MetadataIdType::TmdbMovie) {
        info.tmdbId = !tmdbMovie.isEmpty() ? tmdbMovie : trimmedReqId;
    } else {
        info.tmdbId = firstNonEmpty({tmdbMovie, tmdbTv});
    }

    if (requestedType == MetadataIdType::Douban) {
        info.doubanId = firstNonEmpty({doubanFilm, doubanBook, trimmedReqId});
    } else {
        info.doubanId = firstNonEmpty({doubanFilm, doubanBook});
    }

    if (!isbn13.isEmpty()) {
        info.isbn = isbn13;
    }

    if (requestedType == MetadataIdType::TmdbTv || !tmdbTv.isEmpty()) {
        info.mediaKind = MetadataMediaKind::TvSeries;
    } else if (requestedType == MetadataIdType::TmdbMovie || !tmdbMovie.isEmpty()) {
        info.mediaKind = MetadataMediaKind::Movie;
    } else if (mediaKindHint != MetadataMediaKind::Unknown) {
        info.mediaKind = mediaKindHint;
    } else if (!doubanBook.isEmpty() || !info.isbn.isEmpty()) {
        info.mediaKind = MetadataMediaKind::Book;
    } else if (!doubanFilm.isEmpty() || !info.imdbId.isEmpty()) {
        info.mediaKind = MetadataMediaKind::Movie;
    }

    const QString zhCn = sparqlBindingValue(binding, "zhCnLabel");
    const QString zhHans = sparqlBindingValue(binding, "zhHansLabel");
    const QString zh = sparqlBindingValue(binding, "zhLabel");
    const QString en = sparqlBindingValue(binding, "enLabel");
    const QString mul = sparqlBindingValue(binding, "mulLabel");
    const QString orig =
        firstNonEmpty({sparqlBindingValue(binding, "origTitleVal"), sparqlBindingValue(binding, "origTitle")});

    const QString bestZh = firstNonEmpty({zhCn, zhHans, zh});
    const QString bestEn = firstNonEmpty({en, mul});

    if (requestedType == MetadataIdType::Douban) {
        info.title = firstNonEmpty({bestZh, bestEn, orig});
        info.originalTitle = firstNonEmpty({orig, bestEn, bestZh});
    } else {
        info.title = firstNonEmpty({bestEn, orig, bestZh});
        info.originalTitle = firstNonEmpty({orig, bestZh, bestEn});
    }

    const QString pubDate =
        firstNonEmpty({sparqlBindingValue(binding, "pubDateVal"), sparqlBindingValue(binding, "pubDate"),
                       sparqlBindingValue(binding, "startDateVal"), sparqlBindingValue(binding, "startDate")});
    info.year = extractYearFromText(pubDate);

    const QString zhDesc = sparqlBindingValue(binding, "zhDesc");
    const QString enDesc = sparqlBindingValue(binding, "enDesc");
    info.overview =
        (requestedType == MetadataIdType::Douban) ? firstNonEmpty({zhDesc, enDesc}) : firstNonEmpty({enDesc, zhDesc});

    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    appendUniqueCaseInsensitive(info.searchAliases, info.originalTitle);
    appendUniqueCaseInsensitive(info.searchAliases, bestEn);
    appendUniqueCaseInsensitive(info.searchAliases, bestZh);
    appendUniqueCaseInsensitive(info.searchAliases, zh);
    appendUniqueCaseInsensitive(info.searchAliases, orig);

    const QString aliasesRaw = sparqlBindingValue(binding, "aliases");
    if (!aliasesRaw.isEmpty()) {
        for (const QString& alias : aliasesRaw.split(QLatin1Char('|'), Qt::SkipEmptyParts)) {
            if (info.searchAliases.size() >= kMaxWikidataAliases) {
                break;
            }
            appendUniqueCaseInsensitive(info.searchAliases, alias);
        }
    }

    if (info.title.isEmpty() && info.imdbId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Wikidata entry is missing both title and external IDs."));
    }
    return info;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataJsonParsers.h"

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace btsearcher {
namespace {

using nlohmann::json;

constexpr const char* kTmdbImageBase = "https://image.tmdb.org/t/p/w500";

std::expected<json, QString> parseObject(const QByteArray& raw) {
    json doc = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(QStringLiteral("JSON parse error"));
    }
    if (!doc.is_object()) {
        return std::unexpected(QStringLiteral("Expected top-level JSON object"));
    }
    return doc;
}

QString getString(const json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return {};
    }
    if (it->is_string()) {
        return QString::fromStdString(it->get<std::string>()).trimmed();
    }
    if (it->is_number_integer()) {
        return QString::number(it->get<qint64>());
    }
    return {};
}

qint64 getInt64(const json& obj, const char* key, qint64 fallback = 0) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    if (it->is_number_integer()) {
        return it->get<qint64>();
    }
    if (it->is_number_float()) {
        return static_cast<qint64>(std::llround(it->get<double>()));
    }
    if (it->is_string()) {
        bool ok = false;
        const qint64 v = QString::fromStdString(it->get<std::string>()).trimmed().toLongLong(&ok);
        return ok ? v : fallback;
    }
    return fallback;
}

double getDouble(const json& obj, const char* key, double fallback = -1.0) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    if (it->is_number()) {
        return it->get<double>();
    }
    if (it->is_string()) {
        bool ok = false;
        const double v = QString::fromStdString(it->get<std::string>()).trimmed().toDouble(&ok);
        return ok ? v : fallback;
    }
    return fallback;
}

int extractYear(const QString& text) {
    static const RE2 kYearRe(R"(\b(1\d{3}|20\d{2})\b)");
    std::string cap;
    if (!RE2::PartialMatch(text.toStdString(), kYearRe, &cap)) {
        return 0;
    }
    bool ok = false;
    const int year = QString::fromStdString(cap).toInt(&ok);
    return ok ? year : 0;
}

QString stripSimpleMarkup(const QString& raw) {
    std::string utf8 = raw.toStdString();
    static const RE2 kBrRe(R"((?i)<br\s*/?>)");
    RE2::GlobalReplace(&utf8, kBrRe, "\n");
    static const RE2 kTagRe(R"(<[^>]+>)");
    RE2::GlobalReplace(&utf8, kTagRe, "");
    static const RE2 kBbCodeRe(R"(\[/?(?:b|i|u|s|url(?:=[^\]]+)?|spoiler|quote|raw)\])");
    RE2::GlobalReplace(&utf8, kBbCodeRe, "");
    QString text = QString::fromStdString(utf8);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    return text.trimmed();
}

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

void appendUniqueAlias(QStringList& aliases, const QString& candidate) {
    const QString trimmed = candidate.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : aliases) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    aliases.append(trimmed);
}

QString cleanOmdbField(const QString& value) {
    QString trimmed = value.trimmed();
    if (trimmed.compare(QLatin1String("N/A"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    return trimmed;
}

void populateTmdbCommonFields(const json& obj, bool isTv, MetadataInfo& info) {
    const char* titleKey = isTv ? "name" : "title";
    const char* origTitleKey = isTv ? "original_name" : "original_title";
    const char* dateKey = isTv ? "first_air_date" : "release_date";

    info.title = getString(obj, titleKey);
    info.originalTitle = getString(obj, origTitleKey);
    info.year = extractYear(getString(obj, dateKey));

    const double vote = getDouble(obj, "vote_average", -1.0);
    if (vote > 0.0) {
        info.rating = vote;
    }

    info.posterUrl = normalizePosterPath(getString(obj, "poster_path"));
    info.overview = getString(obj, "overview");

    if (obj.contains("genres") && obj["genres"].is_array()) {
        for (const auto& genreVal : obj["genres"]) {
            if (genreVal.is_object()) {
                const QString name = getString(genreVal, "name");
                if (!name.isEmpty()) {
                    info.genres.append(name);
                }
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);
    appendUniqueAlias(info.searchAliases, info.originalTitle);
}

} // namespace

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbMovieJson(const QByteArray& raw,
                                                                             const QString& fallbackTmdbId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = getString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QStringLiteral("TMDb movie API returned error") : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbMovie;

    const qint64 numericId = getInt64(obj, "id", 0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId = getString(obj, "imdb_id").toLower();
    if (imdbId.isEmpty() && obj.contains("external_ids") && obj["external_ids"].is_object()) {
        imdbId = getString(obj["external_ids"], "imdb_id").toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, false, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("TMDb movie JSON missing title and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbTvJson(const QByteArray& raw,
                                                                          const QString& fallbackTmdbId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = getString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QStringLiteral("TMDb TV API returned error") : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::TmdbTv;

    const qint64 numericId = getInt64(obj, "id", 0);
    info.tmdbId = (numericId > 0) ? QString::number(numericId) : fallbackTmdbId.trimmed();
    info.idValue = info.tmdbId;

    QString imdbId;
    if (obj.contains("external_ids") && obj["external_ids"].is_object()) {
        imdbId = getString(obj["external_ids"], "imdb_id").toLower();
    }
    if (imdbId.isEmpty()) {
        imdbId = getString(obj, "imdb_id").toLower();
    }
    info.imdbId = std::move(imdbId);

    populateTmdbCommonFields(obj, true, info);

    if (info.title.isEmpty() && info.tmdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("TMDb TV JSON missing name and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseTmdbFindJson(const QByteArray& raw,
                                                                            const QString& imdbId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("success") && obj["success"].is_boolean() && !obj["success"].get<bool>()) {
        const QString msg = getString(obj, "status_message");
        return std::unexpected(msg.isEmpty() ? QStringLiteral("TMDb find API returned error") : msg);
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
        return std::unexpected(QStringLiteral("No TMDb movie or TV result found"));
    }

    MetadataInfo info;
    const QString normalizedImdb = imdbId.trimmed().toLower();
    const qint64 numericId = getInt64(*matched, "id", 0);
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
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (getString(obj, "Response").compare(QLatin1String("False"), Qt::CaseInsensitive) == 0) {
        const QString err = getString(obj, "Error");
        return std::unexpected(err.isEmpty() ? QStringLiteral("OMDb returned Response=False") : err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = cleanOmdbField(getString(obj, "imdbID")).toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = fallbackImdbId.trimmed().toLower();
    }
    info.idValue = info.imdbId;

    info.title = cleanOmdbField(getString(obj, "Title"));
    info.year = extractYear(cleanOmdbField(getString(obj, "Year")));

    const QString ratingStr = cleanOmdbField(getString(obj, "imdbRating"));
    if (!ratingStr.isEmpty()) {
        bool ok = false;
        const double parsedRating = ratingStr.toDouble(&ok);
        if (ok && parsedRating >= 0.0) {
            info.rating = parsedRating;
        }
    }

    info.posterUrl = cleanOmdbField(getString(obj, "Poster"));
    info.overview = cleanOmdbField(getString(obj, "Plot"));

    const QString genreStr = cleanOmdbField(getString(obj, "Genre"));
    if (!genreStr.isEmpty()) {
        for (const QString& part : genreStr.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) {
                info.genres.append(trimmed);
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty() && info.imdbId.isEmpty()) {
        return std::unexpected(QStringLiteral("OMDb JSON missing Title and imdbID"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseImdbSuggestionJson(const QByteArray& raw,
                                                                                  const QString& imdbId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (!obj.contains("d") || !obj["d"].is_array() || obj["d"].empty()) {
        return std::unexpected(QStringLiteral("IMDb suggestion JSON contains no results"));
    }

    const QString targetId = imdbId.trimmed().toLower();
    const json* chosen = nullptr;
    for (const auto& item : obj["d"]) {
        if (!item.is_object()) {
            continue;
        }
        const QString itemId = getString(item, "id").toLower();
        if (!targetId.isEmpty() && itemId == targetId) {
            chosen = &item;
            break;
        }
        if (chosen == nullptr && !getString(item, "l").isEmpty()) {
            chosen = &item;
        }
    }

    if (chosen == nullptr) {
        return std::unexpected(QStringLiteral("IMDb suggestion JSON has no usable entry"));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.imdbId = getString(*chosen, "id").toLower();
    if (info.imdbId.isEmpty()) {
        info.imdbId = targetId;
    }
    info.idValue = info.imdbId;

    info.title = getString(*chosen, "l");
    info.year = static_cast<int>(getInt64(*chosen, "y", 0));
    if (chosen->contains("i") && (*chosen)["i"].is_object()) {
        info.posterUrl = getString((*chosen)["i"], "imageUrl");
    }
    info.overview = getString(*chosen, "s");
    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("IMDb suggestion entry missing title"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseOpenLibraryJson(const QByteArray& raw,
                                                                               const QString& isbn) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;
    if (root.empty()) {
        return std::unexpected(QStringLiteral("OpenLibrary returned no book for ISBN"));
    }

    QString matchedKey;
    const json* book = nullptr;
    const std::string expectedKey = "ISBN:" + isbn.trimmed().toStdString();
    if (!isbn.trimmed().isEmpty() && root.contains(expectedKey) && root[expectedKey].is_object()) {
        matchedKey = QString::fromStdString(expectedKey);
        book = &root[expectedKey];
    } else {
        for (auto it = root.begin(); it != root.end(); ++it) {
            if (it.value().is_object()) {
                matchedKey = QString::fromStdString(it.key());
                book = &it.value();
                break;
            }
        }
    }

    if (book == nullptr || book->empty()) {
        return std::unexpected(QStringLiteral("OpenLibrary book entry is empty"));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Isbn;
    info.isbn = isbn.trimmed();
    if (info.isbn.isEmpty() && matchedKey.startsWith(QLatin1String("ISBN:"), Qt::CaseInsensitive)) {
        info.isbn = matchedKey.mid(5).trimmed();
    }
    info.idValue = info.isbn;

    info.title = getString(*book, "title");
    const QString subtitle = getString(*book, "subtitle");
    info.year = extractYear(getString(*book, "publish_date"));

    if (book->contains("cover") && (*book)["cover"].is_object()) {
        const json& cover = (*book)["cover"];
        info.posterUrl = getString(cover, "large");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = getString(cover, "medium");
        }
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = getString(cover, "small");
        }
    }

    QStringList authors;
    if (book->contains("authors") && (*book)["authors"].is_array()) {
        for (const auto& authorVal : (*book)["authors"]) {
            if (authorVal.is_object()) {
                const QString name = getString(authorVal, "name");
                if (!name.isEmpty()) {
                    authors.append(name);
                }
            }
        }
    }

    if (book->contains("notes")) {
        const json& notesVal = (*book)["notes"];
        if (notesVal.is_string()) {
            info.overview = QString::fromStdString(notesVal.get<std::string>()).trimmed();
        } else if (notesVal.is_object()) {
            info.overview = getString(notesVal, "value");
        }
    }
    if (info.overview.isEmpty() && book->contains("excerpts") && (*book)["excerpts"].is_array() &&
        !(*book)["excerpts"].empty() && (*book)["excerpts"][0].is_object()) {
        info.overview = getString((*book)["excerpts"][0], "text");
    }
    if (info.overview.isEmpty() && !authors.isEmpty()) {
        info.overview = QStringLiteral("By %1").arg(authors.join(QStringLiteral(", ")));
    }

    if (book->contains("subjects") && (*book)["subjects"].is_array()) {
        int subjectCount = 0;
        for (const auto& subjVal : (*book)["subjects"]) {
            if (subjVal.is_object()) {
                const QString name = getString(subjVal, "name");
                if (!name.isEmpty()) {
                    info.genres.append(name);
                    if (++subjectCount >= 5) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);
    if (!info.title.isEmpty() && !subtitle.isEmpty()) {
        appendUniqueAlias(info.searchAliases, info.title + QStringLiteral(": ") + subtitle);
    }
    if (!info.title.isEmpty() && !authors.isEmpty()) {
        appendUniqueAlias(info.searchAliases, info.title + QLatin1Char(' ') + authors.first());
    }

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("OpenLibrary book entry missing title"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseSteamAppDetailsJson(const QByteArray& raw,
                                                                                   const QString& appId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;
    if (root.empty()) {
        return std::unexpected(QStringLiteral("Steam appdetails JSON is empty"));
    }

    QString matchedKey;
    const json* entry = nullptr;
    const std::string trimmedAppId = appId.trimmed().toStdString();
    if (!trimmedAppId.empty() && root.contains(trimmedAppId) && root[trimmedAppId].is_object()) {
        matchedKey = QString::fromStdString(trimmedAppId);
        entry = &root[trimmedAppId];
    } else {
        for (auto it = root.begin(); it != root.end(); ++it) {
            if (it.value().is_object()) {
                matchedKey = QString::fromStdString(it.key());
                entry = &it.value();
                break;
            }
        }
    }

    if (entry == nullptr || !entry->contains("success") || !(*entry)["success"].is_boolean() ||
        !(*entry)["success"].get<bool>()) {
        return std::unexpected(QStringLiteral("Steam appdetails returned success=false"));
    }

    if (!entry->contains("data") || !(*entry)["data"].is_object()) {
        return std::unexpected(QStringLiteral("Steam appdetails missing data object"));
    }
    const json& data = (*entry)["data"];

    MetadataInfo info;
    info.idType = MetadataIdType::SteamAppId;
    const qint64 numericAppId = getInt64(data, "steam_appid", 0);
    if (numericAppId > 0) {
        info.steamAppId = QString::number(numericAppId);
    } else if (!appId.trimmed().isEmpty()) {
        info.steamAppId = appId.trimmed();
    } else {
        info.steamAppId = matchedKey;
    }
    info.idValue = info.steamAppId;

    info.title = getString(data, "name");
    if (data.contains("release_date") && data["release_date"].is_object()) {
        info.year = extractYear(getString(data["release_date"], "date"));
    }

    if (data.contains("metacritic") && data["metacritic"].is_object()) {
        const qint64 metacritic = getInt64(data["metacritic"], "score", 0);
        if (metacritic > 0) {
            info.rating = static_cast<double>(metacritic) / 10.0;
        }
    }

    info.posterUrl = getString(data, "header_image");
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = getString(data, "capsule_image");
    }
    info.overview = getString(data, "short_description");

    if (data.contains("genres") && data["genres"].is_array()) {
        for (const auto& genreVal : data["genres"]) {
            if (genreVal.is_object()) {
                const QString desc = getString(genreVal, "description");
                if (!desc.isEmpty()) {
                    info.genres.append(desc);
                }
            }
        }
    }

    appendUniqueAlias(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(QStringLiteral("Steam appdetails missing name"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseBangumiSubjectJson(const QByteArray& raw,
                                                                                  const QString& fallbackId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (!obj.contains("id") && !obj.contains("name") && !obj.contains("name_cn")) {
        const QString err = getString(obj, "description");
        return std::unexpected(err.isEmpty() ? QStringLiteral("Bangumi subject not found") : err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Bangumi;

    const qint64 numericId = getInt64(obj, "id", 0);
    info.bangumiId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.bangumiId;

    const QString nameCn = getString(obj, "name_cn");
    const QString nameOrig = getString(obj, "name");
    info.title = !nameCn.isEmpty() ? nameCn : nameOrig;
    info.originalTitle = nameOrig;

    info.year = extractYear(getString(obj, "date"));

    if (obj.contains("rating") && obj["rating"].is_object()) {
        const double score = getDouble(obj["rating"], "score", -1.0);
        if (score > 0.0) {
            info.rating = score;
        }
    }

    if (obj.contains("images") && obj["images"].is_object()) {
        const json& images = obj["images"];
        info.posterUrl = getString(images, "common");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = getString(images, "medium");
        }
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = getString(images, "large");
        }
    }

    QString summary = getString(obj, "summary");
    summary.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    info.overview = summary.trimmed();

    if (obj.contains("tags") && obj["tags"].is_array()) {
        int tagCount = 0;
        for (const auto& tagVal : obj["tags"]) {
            if (tagVal.is_object()) {
                const QString tagName = getString(tagVal, "name");
                if (!tagName.isEmpty() && !info.genres.contains(tagName, Qt::CaseInsensitive)) {
                    info.genres.append(tagName);
                    if (++tagCount >= 6) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueAlias(info.searchAliases, nameCn);
    appendUniqueAlias(info.searchAliases, nameOrig);

    if (obj.contains("infobox") && obj["infobox"].is_array()) {
        for (const auto& entry : obj["infobox"]) {
            if (!entry.is_object() || getString(entry, "key") != QStringLiteral("别名")) {
                continue;
            }
            const auto it = entry.find("value");
            if (it == entry.end()) {
                continue;
            }
            if (it->is_string()) {
                appendUniqueAlias(info.searchAliases, QString::fromStdString(it->get<std::string>()));
            } else if (it->is_array()) {
                for (const auto& item : *it) {
                    if (item.is_object()) {
                        appendUniqueAlias(info.searchAliases, getString(item, "v"));
                    } else if (item.is_string()) {
                        appendUniqueAlias(info.searchAliases, QString::fromStdString(item.get<std::string>()));
                    }
                }
            }
        }
    }

    if (info.title.isEmpty() && info.bangumiId.isEmpty()) {
        return std::unexpected(QStringLiteral("Bangumi subject JSON missing title and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseAniListGraphQlJson(const QByteArray& raw,
                                                                                  const QString& fallbackId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (root.contains("errors") && root["errors"].is_array() && !root["errors"].empty() &&
        root["errors"][0].is_object()) {
        const QString msg = getString(root["errors"][0], "message");
        return std::unexpected(msg.isEmpty() ? QStringLiteral("AniList GraphQL error") : msg);
    }

    if (!root.contains("data") || !root["data"].is_object() || !root["data"].contains("Media") ||
        !root["data"]["Media"].is_object()) {
        return std::unexpected(QStringLiteral("AniList response missing Media object"));
    }
    const json& media = root["data"]["Media"];

    MetadataInfo info;
    info.idType = MetadataIdType::AniList;
    const qint64 numericId = getInt64(media, "id", 0);
    info.anilistId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.anilistId;

    QString romaji;
    QString english;
    QString nativeTitle;
    if (media.contains("title") && media["title"].is_object()) {
        const json& titleObj = media["title"];
        romaji = getString(titleObj, "romaji");
        english = getString(titleObj, "english");
        nativeTitle = getString(titleObj, "native");
    }

    if (!english.isEmpty()) {
        info.title = english;
    } else if (!romaji.isEmpty()) {
        info.title = romaji;
    } else {
        info.title = nativeTitle;
    }
    info.originalTitle = !nativeTitle.isEmpty() ? nativeTitle : romaji;

    if (media.contains("startDate") && media["startDate"].is_object()) {
        info.year = static_cast<int>(getInt64(media["startDate"], "year", 0));
    }
    if (info.year <= 0) {
        info.year = static_cast<int>(getInt64(media, "seasonYear", 0));
    }

    const double avgScore = getDouble(media, "averageScore", -1.0);
    if (avgScore > 0.0) {
        info.rating = std::clamp(avgScore / 10.0, 0.0, 10.0);
    }

    if (media.contains("coverImage") && media["coverImage"].is_object()) {
        const json& cover = media["coverImage"];
        info.posterUrl = getString(cover, "large");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = getString(cover, "medium");
        }
    }

    info.overview = stripSimpleMarkup(getString(media, "description"));

    if (media.contains("genres") && media["genres"].is_array()) {
        int count = 0;
        for (const auto& g : media["genres"]) {
            if (g.is_string()) {
                const QString name = QString::fromStdString(g.get<std::string>()).trimmed();
                if (!name.isEmpty()) {
                    info.genres.append(name);
                    if (++count >= 6) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueAlias(info.searchAliases, english);
    appendUniqueAlias(info.searchAliases, romaji);
    appendUniqueAlias(info.searchAliases, nativeTitle);
    if (media.contains("synonyms") && media["synonyms"].is_array()) {
        for (const auto& syn : media["synonyms"]) {
            if (syn.is_string()) {
                appendUniqueAlias(info.searchAliases, QString::fromStdString(syn.get<std::string>()));
            }
        }
    }

    if (info.title.isEmpty() && info.anilistId.isEmpty()) {
        return std::unexpected(QStringLiteral("AniList Media missing title and id"));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseVndbJson(const QByteArray& raw,
                                                                        const QString& fallbackId) {
    auto objExp = parseObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (!root.contains("results") || !root["results"].is_array() || root["results"].empty() ||
        !root["results"][0].is_object()) {
        return std::unexpected(QStringLiteral("VNDB returned no visual novel entry"));
    }
    const json& vn = root["results"][0];

    MetadataInfo info;
    info.idType = MetadataIdType::Vndb;
    info.vndbId = getString(vn, "id").toLower();
    if (info.vndbId.isEmpty()) {
        info.vndbId = fallbackId.trimmed().toLower();
    }
    info.idValue = info.vndbId;

    info.title = getString(vn, "title");
    info.originalTitle = getString(vn, "alttitle");
    info.year = extractYear(getString(vn, "released"));

    const double rating = getDouble(vn, "rating", -1.0);
    if (rating > 0.0) {
        info.rating = std::clamp(rating / 10.0, 0.0, 10.0);
    }

    if (vn.contains("image") && vn["image"].is_object()) {
        info.posterUrl = getString(vn["image"], "url");
    }

    info.overview = stripSimpleMarkup(getString(vn, "description"));

    appendUniqueAlias(info.searchAliases, info.title);
    appendUniqueAlias(info.searchAliases, info.originalTitle);
    if (vn.contains("titles") && vn["titles"].is_array()) {
        for (const auto& t : vn["titles"]) {
            if (t.is_object()) {
                appendUniqueAlias(info.searchAliases, getString(t, "title"));
                appendUniqueAlias(info.searchAliases, getString(t, "latin"));
            }
        }
    }

    if (info.title.isEmpty() && info.vndbId.isEmpty()) {
        return std::unexpected(QStringLiteral("VNDB entry missing title and id"));
    }
    return info;
}

} // namespace btsearcher

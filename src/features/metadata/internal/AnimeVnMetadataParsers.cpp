// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataJsonParsers.h"
#include "features/metadata/internal/MetadataParserCommon.h"

#include <algorithm>
#include <string>

namespace btsearcher {
namespace {

using detail::extractYearFromText;
using detail::jsonTrimmedString;
using detail::parseJsonObject;
using detail::stripMetadataMarkup;
using nlohmann::json;

MetadataMediaKind mediaKindFromBangumiType(int subjectType) {
    switch (subjectType) {
    case 1:
        return MetadataMediaKind::Book;
    case 2:
        return MetadataMediaKind::Anime;
    case 3:
        return MetadataMediaKind::Music;
    case 4:
        return MetadataMediaKind::Game;
    case 6:
        return MetadataMediaKind::TvSeries;
    default:
        return MetadataMediaKind::Anime;
    }
}

} // namespace

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseBangumiSubjectJson(const QByteArray& raw,
                                                                                  const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (!obj.contains("id") && !obj.contains("name") && !obj.contains("name_cn")) {
        const QString err = jsonTrimmedString(obj, "description");
        return std::unexpected(err.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "Bangumi subject was not found.")
                                             : err);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Bangumi;
    info.mediaKind = mediaKindFromBangumiType(jsonInt(obj, "type", 2));

    const qint64 numericId = jsonInt64(obj, "id", 0);
    info.bangumiId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.bangumiId;

    const QString nameCn = jsonTrimmedString(obj, "name_cn");
    const QString nameOrig = jsonTrimmedString(obj, "name");
    info.title = !nameCn.isEmpty() ? nameCn : nameOrig;
    info.originalTitle = nameOrig;

    info.year = extractYearFromText(jsonTrimmedString(obj, "date"));

    if (obj.contains("rating") && obj["rating"].is_object()) {
        const double score = jsonDouble(obj["rating"], "score", -1.0);
        if (score > 0.0) {
            info.rating = score;
        }
    }

    if (obj.contains("images") && obj["images"].is_object()) {
        const json& images = obj["images"];
        info.posterUrl = jsonTrimmedString(images, "common");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(images, "medium");
        }
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(images, "large");
        }
    }

    QString summary = jsonTrimmedString(obj, "summary");
    summary.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    info.overview = summary.trimmed();

    if (obj.contains("tags") && obj["tags"].is_array()) {
        int tagCount = 0;
        for (const auto& tagVal : obj["tags"]) {
            if (tagVal.is_object()) {
                const QString tagName = jsonTrimmedString(tagVal, "name");
                if (!tagName.isEmpty() && !info.genres.contains(tagName, Qt::CaseInsensitive)) {
                    info.genres.append(tagName);
                    if (++tagCount >= 6) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, nameCn);
    appendUniqueCaseInsensitive(info.searchAliases, nameOrig);

    if (obj.contains("infobox") && obj["infobox"].is_array()) {
        for (const auto& entry : obj["infobox"]) {
            if (!entry.is_object() || jsonTrimmedString(entry, "key") != QStringLiteral("别名")) {
                continue;
            }
            const auto it = entry.find("value");
            if (it == entry.end()) {
                continue;
            }
            if (it->is_string()) {
                appendUniqueCaseInsensitive(info.searchAliases, jsonString(*it));
            } else if (it->is_array()) {
                for (const auto& item : *it) {
                    if (item.is_object()) {
                        appendUniqueCaseInsensitive(info.searchAliases, jsonTrimmedString(item, "v"));
                    } else if (item.is_string()) {
                        appendUniqueCaseInsensitive(info.searchAliases, jsonString(item));
                    }
                }
            }
        }
    }

    if (info.title.isEmpty() && info.bangumiId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Bangumi subject response is missing both title and ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseAniListGraphQlJson(const QByteArray& raw,
                                                                                  const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (root.contains("errors") && root["errors"].is_array() && !root["errors"].empty() &&
        root["errors"][0].is_object()) {
        const QString msg = jsonTrimmedString(root["errors"][0], "message");
        return std::unexpected(msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver",
                                                                           "AniList GraphQL API returned an error.")
                                             : msg);
    }

    if (!root.contains("data") || !root["data"].is_object() || !root["data"].contains("Media") ||
        !root["data"]["Media"].is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "AniList response is missing the Media object."));
    }
    const json& media = root["data"]["Media"];

    MetadataInfo info;
    info.idType = MetadataIdType::AniList;
    const QString mediaType = jsonTrimmedString(media, "type").toUpper();
    info.mediaKind = (mediaType == QLatin1String("MANGA")) ? MetadataMediaKind::Book : MetadataMediaKind::Anime;

    const qint64 numericId = jsonInt64(media, "id", 0);
    info.anilistId = (numericId > 0) ? QString::number(numericId) : fallbackId.trimmed();
    info.idValue = info.anilistId;

    QString romaji;
    QString english;
    QString nativeTitle;
    if (media.contains("title") && media["title"].is_object()) {
        const json& titleObj = media["title"];
        romaji = jsonTrimmedString(titleObj, "romaji");
        english = jsonTrimmedString(titleObj, "english");
        nativeTitle = jsonTrimmedString(titleObj, "native");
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
        info.year = jsonInt(media["startDate"], "year", 0);
    }
    if (info.year <= 0) {
        info.year = jsonInt(media, "seasonYear", 0);
    }

    const double avgScore = jsonDouble(media, "averageScore", -1.0);
    if (avgScore > 0.0) {
        info.rating = std::clamp(avgScore / 10.0, 0.0, 10.0);
    }

    if (media.contains("coverImage") && media["coverImage"].is_object()) {
        const json& cover = media["coverImage"];
        info.posterUrl = jsonTrimmedString(cover, "large");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(cover, "medium");
        }
    }

    info.overview = stripMetadataMarkup(jsonTrimmedString(media, "description"));

    if (media.contains("genres") && media["genres"].is_array()) {
        int count = 0;
        for (const auto& g : media["genres"]) {
            if (g.is_string()) {
                const QString name = jsonString(g).trimmed();
                if (!name.isEmpty()) {
                    info.genres.append(name);
                    if (++count >= 6) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, english);
    appendUniqueCaseInsensitive(info.searchAliases, romaji);
    appendUniqueCaseInsensitive(info.searchAliases, nativeTitle);
    if (media.contains("synonyms") && media["synonyms"].is_array()) {
        for (const auto& syn : media["synonyms"]) {
            if (syn.is_string()) {
                appendUniqueCaseInsensitive(info.searchAliases, jsonString(syn));
            }
        }
    }

    if (info.title.isEmpty() && info.anilistId.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "AniList Media entry is missing both title and ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseVndbJson(const QByteArray& raw,
                                                                        const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (!root.contains("results") || !root["results"].is_array() || root["results"].empty() ||
        !root["results"][0].is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "VNDB returned no matching visual novel entry."));
    }
    const json& vn = root["results"][0];

    MetadataInfo info;
    info.idType = MetadataIdType::Vndb;
    info.mediaKind = MetadataMediaKind::Game;
    info.vndbId = jsonTrimmedString(vn, "id").toLower();
    if (info.vndbId.isEmpty()) {
        info.vndbId = fallbackId.trimmed().toLower();
    }
    info.idValue = info.vndbId;

    info.title = jsonTrimmedString(vn, "title");
    info.originalTitle = jsonTrimmedString(vn, "alttitle");
    info.year = extractYearFromText(jsonTrimmedString(vn, "released"));

    const double rating = jsonDouble(vn, "rating", -1.0);
    if (rating > 0.0) {
        info.rating = std::clamp(rating / 10.0, 0.0, 10.0);
    }

    if (vn.contains("image") && vn["image"].is_object()) {
        info.posterUrl = jsonTrimmedString(vn["image"], "url");
    }

    info.overview = stripMetadataMarkup(jsonTrimmedString(vn, "description"));

    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    appendUniqueCaseInsensitive(info.searchAliases, info.originalTitle);
    if (vn.contains("titles") && vn["titles"].is_array()) {
        for (const auto& t : vn["titles"]) {
            if (t.is_object()) {
                appendUniqueCaseInsensitive(info.searchAliases, jsonTrimmedString(t, "title"));
                appendUniqueCaseInsensitive(info.searchAliases, jsonTrimmedString(t, "latin"));
            }
        }
    }

    if (info.title.isEmpty() && info.vndbId.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "VNDB entry is missing both title and ID."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseMangaDexJson(const QByteArray& raw,
                                                                            const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;
    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "MangaDex response is missing data object."));
    }
    const json& data = *dataIt;
    const auto attrIt = data.find("attributes");
    if (attrIt == data.end() || !attrIt->is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "MangaDex response is missing attributes object."));
    }
    const json& attr = *attrIt;

    MetadataInfo info;
    info.idType = MetadataIdType::MangaDex;
    info.mediaKind = MetadataMediaKind::Anime;
    info.mangaDexId = jsonTrimmedString(data, "id");
    if (info.mangaDexId.isEmpty()) {
        info.mangaDexId = fallbackId.trimmed().toLower();
    }
    info.idValue = info.mangaDexId;
    info.year = jsonInt(attr, "year", 0);

    if (const auto titleIt = attr.find("title"); titleIt != attr.end() && titleIt->is_object()) {
        for (const char* key : {"en", "zh", "zh-hk", "ja-ro", "ja"}) {
            if (const QString val = jsonTrimmedString(*titleIt, key); !val.isEmpty()) {
                if (info.title.isEmpty()) {
                    info.title = val;
                }
                appendUniqueCaseInsensitive(info.searchAliases, val);
            }
        }
        for (auto it = titleIt->begin(); it != titleIt->end(); ++it) {
            if (it.value().is_string()) {
                const QString val = jsonString(it.value()).trimmed();
                if (!val.isEmpty()) {
                    if (info.title.isEmpty()) {
                        info.title = val;
                    }
                    appendUniqueCaseInsensitive(info.searchAliases, val);
                }
            }
        }
    }

    if (const auto altIt = attr.find("altTitles"); altIt != attr.end() && altIt->is_array()) {
        for (const auto& altObj : *altIt) {
            if (!altObj.is_object()) {
                continue;
            }
            for (auto it = altObj.begin(); it != altObj.end(); ++it) {
                if (!it.value().is_string()) {
                    continue;
                }
                const QString val = jsonString(it.value()).trimmed();
                if (val.isEmpty()) {
                    continue;
                }
                if (info.originalTitle.isEmpty() && (it.key() == "ja" || it.key() == "zh")) {
                    info.originalTitle = val;
                }
                appendUniqueCaseInsensitive(info.searchAliases, val);
            }
        }
    }

    if (const auto descIt = attr.find("description"); descIt != attr.end() && descIt->is_object()) {
        for (const char* key : {"en", "zh", "zh-hk", "ja"}) {
            if (const QString val = jsonTrimmedString(*descIt, key); !val.isEmpty()) {
                info.overview = val.left(500);
                break;
            }
        }
    }

    if (const auto relIt = data.find("relationships"); relIt != data.end() && relIt->is_array()) {
        for (const auto& rel : *relIt) {
            if (rel.is_object() && jsonTrimmedString(rel, "type") == QLatin1String("cover_art") &&
                rel.contains("attributes") && rel["attributes"].is_object()) {
                const QString fileName = jsonTrimmedString(rel["attributes"], "fileName");
                if (!fileName.isEmpty() && !info.mangaDexId.isEmpty()) {
                    info.posterUrl = QStringLiteral("https://uploads.mangadex.org/covers/%1/%2.512.jpg")
                                         .arg(info.mangaDexId, fileName);
                    break;
                }
            }
        }
    }

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "MangaDex entry is missing a title."));
    }
    return info;
}

} // namespace btsearcher

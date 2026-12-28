// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataJsonParsers.h"
#include "features/metadata/internal/MetadataParserCommon.h"

#include <QStringList>

#include <string>

namespace btsearcher {
namespace {

using detail::extractYearFromText;
using detail::jsonTrimmedString;
using detail::parseJsonObject;
using nlohmann::json;

QString combineArtistAndWork(const QString& artist, const QString& work) {
    if (!artist.isEmpty() && !work.isEmpty()) {
        return artist + QStringLiteral(" - ") + work;
    }
    return !work.isEmpty() ? work : artist;
}

QString extractDeezerCover(const json& obj) {
    for (const std::string_view key : {"cover_big", "cover_medium", "cover_xl", "cover"}) {
        const QString url = jsonTrimmedString(obj, key);
        if (!url.isEmpty()) {
            return url;
        }
    }
    return {};
}

QString upgradeItunesArtwork(const QString& rawUrl) {
    QString url = rawUrl.trimmed();
    if (url.isEmpty()) {
        return {};
    }
    url.replace(QStringLiteral("100x100bb"), QStringLiteral("600x600bb"));
    url.replace(QStringLiteral("60x60bb"), QStringLiteral("600x600bb"));
    return url;
}

} // namespace

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseOpenLibraryJson(const QByteArray& raw,
                                                                               const QString& isbn) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;
    if (root.empty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "OpenLibrary returned no book for this ISBN."));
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
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "OpenLibrary book entry is empty."));
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Isbn;
    info.mediaKind = MetadataMediaKind::Book;
    info.isbn = isbn.trimmed();
    if (info.isbn.isEmpty() && matchedKey.startsWith(QLatin1String("ISBN:"), Qt::CaseInsensitive)) {
        info.isbn = matchedKey.mid(5).trimmed();
    }
    info.idValue = info.isbn;

    info.title = jsonTrimmedString(*book, "title");
    const QString subtitle = jsonTrimmedString(*book, "subtitle");
    info.year = extractYearFromText(jsonTrimmedString(*book, "publish_date"));

    if (book->contains("cover") && (*book)["cover"].is_object()) {
        const json& cover = (*book)["cover"];
        info.posterUrl = jsonTrimmedString(cover, "large");
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(cover, "medium");
        }
        if (info.posterUrl.isEmpty()) {
            info.posterUrl = jsonTrimmedString(cover, "small");
        }
    }

    QStringList authors;
    if (book->contains("authors") && (*book)["authors"].is_array()) {
        for (const auto& authorVal : (*book)["authors"]) {
            if (authorVal.is_object()) {
                const QString name = jsonTrimmedString(authorVal, "name");
                if (!name.isEmpty()) {
                    authors.append(name);
                }
            }
        }
    }

    if (book->contains("notes")) {
        const json& notesVal = (*book)["notes"];
        if (notesVal.is_string()) {
            info.overview = jsonString(notesVal).trimmed();
        } else if (notesVal.is_object()) {
            info.overview = jsonTrimmedString(notesVal, "value");
        }
    }
    if (info.overview.isEmpty() && book->contains("excerpts") && (*book)["excerpts"].is_array() &&
        !(*book)["excerpts"].empty() && (*book)["excerpts"][0].is_object()) {
        info.overview = jsonTrimmedString((*book)["excerpts"][0], "text");
    }
    if (info.overview.isEmpty() && !authors.isEmpty()) {
        info.overview = QStringLiteral("By %1").arg(authors.join(QStringLiteral(", ")));
    }

    if (book->contains("subjects") && (*book)["subjects"].is_array()) {
        int subjectCount = 0;
        for (const auto& subjVal : (*book)["subjects"]) {
            if (subjVal.is_object()) {
                const QString name = jsonTrimmedString(subjVal, "name");
                if (!name.isEmpty()) {
                    info.genres.append(name);
                    if (++subjectCount >= 5) {
                        break;
                    }
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    if (!info.title.isEmpty() && !subtitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.title + QStringLiteral(": ") + subtitle);
    }
    if (!info.title.isEmpty() && !authors.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.title + QLatin1Char(' ') + authors.first());
    }

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "OpenLibrary book entry is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseSteamAppDetailsJson(const QByteArray& raw,
                                                                                   const QString& appId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;
    if (root.empty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Steam Store response is empty."));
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
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Steam Store did not find details for this AppID."));
    }

    if (!entry->contains("data") || !(*entry)["data"].is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Steam Store response is missing the data object."));
    }
    const json& data = (*entry)["data"];

    MetadataInfo info;
    info.idType = MetadataIdType::SteamAppId;
    info.mediaKind = MetadataMediaKind::Game;

    const qint64 numericAppId = jsonInt64(data, "steam_appid", 0);
    if (numericAppId > 0) {
        info.steamAppId = QString::number(numericAppId);
    } else if (!appId.trimmed().isEmpty()) {
        info.steamAppId = appId.trimmed();
    } else {
        info.steamAppId = matchedKey;
    }
    info.idValue = info.steamAppId;

    info.title = jsonTrimmedString(data, "name");
    if (data.contains("release_date") && data["release_date"].is_object()) {
        info.year = extractYearFromText(jsonTrimmedString(data["release_date"], "date"));
    }

    if (data.contains("metacritic") && data["metacritic"].is_object()) {
        const qint64 metacritic = jsonInt64(data["metacritic"], "score", 0);
        if (metacritic > 0) {
            info.rating = static_cast<double>(metacritic) / 10.0;
        }
    }

    info.posterUrl = jsonTrimmedString(data, "header_image");
    if (info.posterUrl.isEmpty()) {
        info.posterUrl = jsonTrimmedString(data, "capsule_image");
    }
    info.overview = jsonTrimmedString(data, "short_description");

    if (data.contains("genres") && data["genres"].is_array()) {
        for (const auto& genreVal : data["genres"]) {
            if (genreVal.is_object()) {
                const QString desc = jsonTrimmedString(genreVal, "description");
                if (!desc.isEmpty()) {
                    info.genres.append(desc);
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, info.title);

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Steam Store entry is missing a game name."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseDeezerAlbumJson(const QByteArray& raw,
                                                                               const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("error") && obj["error"].is_object()) {
        const QString msg = jsonTrimmedString(obj["error"], "message");
        return std::unexpected(
            msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver", "Deezer album was not found.")
                          : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Deezer;
    info.mediaKind = MetadataMediaKind::Music;

    const qint64 numericId = jsonInt64(obj, "id", 0);
    if (numericId > 0) {
        info.deezerId = QStringLiteral("album:") + QString::number(numericId);
    } else {
        const QString trimmedFallback = fallbackId.trimmed();
        if (trimmedFallback.startsWith(QLatin1String("album:"), Qt::CaseInsensitive)) {
            info.deezerId = trimmedFallback.toLower();
        } else if (!trimmedFallback.isEmpty()) {
            info.deezerId = QStringLiteral("album:") + trimmedFallback;
        }
    }
    info.idValue = info.deezerId;

    const QString albumTitle = jsonTrimmedString(obj, "title");
    if (obj.contains("artist") && obj["artist"].is_object()) {
        info.artistName = jsonTrimmedString(obj["artist"], "name");
    }

    info.title = combineArtistAndWork(info.artistName, albumTitle);
    info.originalTitle = albumTitle;
    info.year = extractYearFromText(jsonTrimmedString(obj, "release_date"));
    info.posterUrl = extractDeezerCover(obj);
    info.musicSourceUrl = jsonTrimmedString(obj, "link");

    if (obj.contains("genres") && obj["genres"].is_object() && obj["genres"].contains("data") &&
        obj["genres"]["data"].is_array()) {
        for (const auto& genreVal : obj["genres"]["data"]) {
            if (genreVal.is_object()) {
                const QString name = jsonTrimmedString(genreVal, "name");
                if (!name.isEmpty()) {
                    appendUniqueCaseInsensitive(info.genres, name);
                }
            }
        }
    }

    QStringList overviewParts;
    const int nbTracks = jsonInt(obj, "nb_tracks", 0);
    if (nbTracks > 0) {
        overviewParts.append(QStringLiteral("%1 tracks").arg(nbTracks));
    }
    const QString label = jsonTrimmedString(obj, "label");
    if (!label.isEmpty()) {
        overviewParts.append(label);
    }
    info.overview = overviewParts.join(QStringLiteral(" · "));

    if (!info.artistName.isEmpty() && !albumTitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.artistName + QLatin1Char(' ') + albumTitle);
    }
    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    appendUniqueCaseInsensitive(info.searchAliases, albumTitle);

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Deezer album response is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseDeezerTrackJson(const QByteArray& raw,
                                                                               const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& obj = *objExp;

    if (obj.contains("error") && obj["error"].is_object()) {
        const QString msg = jsonTrimmedString(obj["error"], "message");
        return std::unexpected(
            msg.isEmpty() ? QCoreApplication::translate("btsearcher::MetadataResolver", "Deezer track was not found.")
                          : msg);
    }

    MetadataInfo info;
    info.idType = MetadataIdType::Deezer;
    info.mediaKind = MetadataMediaKind::Music;

    const qint64 numericId = jsonInt64(obj, "id", 0);
    if (numericId > 0) {
        info.deezerId = QStringLiteral("track:") + QString::number(numericId);
    } else {
        const QString trimmedFallback = fallbackId.trimmed();
        if (trimmedFallback.startsWith(QLatin1String("track:"), Qt::CaseInsensitive)) {
            info.deezerId = trimmedFallback.toLower();
        } else if (!trimmedFallback.isEmpty()) {
            info.deezerId = QStringLiteral("track:") + trimmedFallback;
        }
    }
    info.idValue = info.deezerId;

    const QString trackTitle = jsonTrimmedString(obj, "title");
    if (obj.contains("artist") && obj["artist"].is_object()) {
        info.artistName = jsonTrimmedString(obj["artist"], "name");
    }

    QString albumTitle;
    QString albumReleaseDate;
    if (obj.contains("album") && obj["album"].is_object()) {
        const json& album = obj["album"];
        albumTitle = jsonTrimmedString(album, "title");
        albumReleaseDate = jsonTrimmedString(album, "release_date");
        info.posterUrl = extractDeezerCover(album);
    }

    info.title = combineArtistAndWork(info.artistName, trackTitle);
    info.originalTitle = !albumTitle.isEmpty() ? albumTitle : trackTitle;
    info.year = extractYearFromText(jsonTrimmedString(obj, "release_date"));
    if (info.year <= 0) {
        info.year = extractYearFromText(albumReleaseDate);
    }
    info.musicSourceUrl = jsonTrimmedString(obj, "link");
    if (!albumTitle.isEmpty()) {
        info.overview = QStringLiteral("Album: %1").arg(albumTitle);
    }

    if (!info.artistName.isEmpty() && !trackTitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.artistName + QLatin1Char(' ') + trackTitle);
    }
    if (!info.artistName.isEmpty() && !albumTitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.artistName + QLatin1Char(' ') + albumTitle);
    }
    appendUniqueCaseInsensitive(info.searchAliases, albumTitle);
    appendUniqueCaseInsensitive(info.searchAliases, trackTitle);

    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Deezer track response is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString>
MetadataJsonParsers::parseItunesJson(const QByteArray& raw, MetadataIdType requestedType, const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    if (!root.contains("results") || !root["results"].is_array() || root["results"].empty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Apple Music / iTunes returned no matching music entry."));
    }

    const json* chosen = nullptr;
    for (const auto& item : root["results"]) {
        if (!item.is_object()) {
            continue;
        }
        const QString wrapperType = jsonTrimmedString(item, "wrapperType").toLower();
        const QString collectionType = jsonTrimmedString(item, "collectionType").toLower();
        if (wrapperType == QLatin1String("collection") || collectionType == QLatin1String("album")) {
            chosen = &item;
            break;
        }
        if (chosen == nullptr) {
            chosen = &item;
        }
    }

    if (chosen == nullptr) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Apple Music / iTunes response contains no usable entry."));
    }

    MetadataInfo info;
    info.idType = requestedType;
    info.mediaKind = MetadataMediaKind::Music;

    const qint64 collectionId = jsonInt64(*chosen, "collectionId", 0);
    const qint64 trackId = jsonInt64(*chosen, "trackId", 0);
    if (collectionId > 0) {
        info.itunesId = QString::number(collectionId);
    } else if (trackId > 0) {
        info.itunesId = QString::number(trackId);
    } else if (requestedType == MetadataIdType::Itunes) {
        info.itunesId = fallbackId.trimmed();
    }

    info.idValue = (requestedType == MetadataIdType::MusicQuery && !fallbackId.trimmed().isEmpty())
                       ? fallbackId.trimmed()
                       : info.itunesId;

    info.artistName = jsonTrimmedString(*chosen, "artistName");
    const QString albumTitle = jsonTrimmedString(*chosen, "collectionName");
    const QString trackTitle = jsonTrimmedString(*chosen, "trackName");
    const QString primaryWork = !albumTitle.isEmpty() ? albumTitle : trackTitle;

    info.title = combineArtistAndWork(info.artistName, primaryWork);
    info.originalTitle = primaryWork;
    info.year = extractYearFromText(jsonTrimmedString(*chosen, "releaseDate"));

    const QString artwork100 = jsonTrimmedString(*chosen, "artworkUrl100");
    const QString artwork60 = jsonTrimmedString(*chosen, "artworkUrl60");
    info.posterUrl = upgradeItunesArtwork(!artwork100.isEmpty() ? artwork100 : artwork60);

    info.musicSourceUrl = jsonTrimmedString(*chosen, "collectionViewUrl");
    if (info.musicSourceUrl.isEmpty()) {
        info.musicSourceUrl = jsonTrimmedString(*chosen, "trackViewUrl");
    }

    const QString genre = jsonTrimmedString(*chosen, "primaryGenreName");
    if (!genre.isEmpty()) {
        appendUniqueCaseInsensitive(info.genres, genre);
    }

    const QString copyright = jsonTrimmedString(*chosen, "copyright");
    const int trackCount = jsonInt(*chosen, "trackCount", 0);
    QStringList overviewParts;
    if (trackCount > 0) {
        overviewParts.append(QStringLiteral("%1 tracks").arg(trackCount));
    }
    if (!copyright.isEmpty()) {
        overviewParts.append(copyright);
    }
    info.overview = overviewParts.join(QStringLiteral(" · "));

    if (!info.artistName.isEmpty() && !albumTitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.artistName + QLatin1Char(' ') + albumTitle);
    }
    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    appendUniqueCaseInsensitive(info.searchAliases, albumTitle);
    if (!info.artistName.isEmpty() && !trackTitle.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.artistName + QLatin1Char(' ') + trackTitle);
    }

    if (info.title.isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Apple Music / iTunes entry is missing a title."));
    }
    return info;
}

std::expected<MetadataInfo, QString> MetadataJsonParsers::parseOpenLibraryWorkJson(const QByteArray& raw,
                                                                                   const QString& fallbackId) {
    auto objExp = parseJsonObject(raw);
    if (!objExp) {
        return std::unexpected(objExp.error());
    }
    const json& root = *objExp;

    MetadataInfo info;
    info.idType = MetadataIdType::OpenLibrary;
    info.mediaKind = MetadataMediaKind::Book;
    QString key = jsonTrimmedString(root, "key");
    if (key.startsWith(QLatin1String("/works/"))) {
        key = key.mid(7);
    }
    info.openLibraryId = !key.isEmpty() ? key.toUpper() : fallbackId.trimmed().toUpper();
    info.idValue = info.openLibraryId;
    info.title = jsonTrimmedString(root, "title");
    const QString subtitle = jsonTrimmedString(root, "subtitle");
    if (!subtitle.isEmpty() && !info.title.isEmpty()) {
        appendUniqueCaseInsensitive(info.searchAliases, info.title + QStringLiteral(": ") + subtitle);
    }

    if (const auto descIt = root.find("description"); descIt != root.end()) {
        if (descIt->is_string()) {
            info.overview = jsonString(*descIt).trimmed().left(500);
        } else if (descIt->is_object()) {
            info.overview = jsonTrimmedString(*descIt, "value").left(500);
        }
    }

    if (const auto coversIt = root.find("covers");
        coversIt != root.end() && coversIt->is_array() && !coversIt->empty()) {
        if (const int coverId = jsonInt((*coversIt)[0], 0); coverId > 0) {
            info.posterUrl = QStringLiteral("https://covers.openlibrary.org/b/id/%1-L.jpg").arg(coverId);
        }
    }

    if (const auto subjIt = root.find("subjects"); subjIt != root.end() && subjIt->is_array()) {
        int count = 0;
        for (const auto& s : *subjIt) {
            if (s.is_string()) {
                appendUniqueCaseInsensitive(info.genres, jsonString(s));
                if (++count >= 6) {
                    break;
                }
            }
        }
    }

    appendUniqueCaseInsensitive(info.searchAliases, info.title);
    if (info.title.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Open Library work entry is missing a title."));
    }
    return info;
}

} // namespace btsearcher

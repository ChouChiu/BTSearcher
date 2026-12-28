// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>

namespace btsearcher {

enum class MetadataIdType {
    None,
    Imdb,
    TmdbMovie,
    TmdbTv,
    Isbn,
    SteamAppId,
    Bangumi,
    AniList,
    Vndb,
    Douban,
    TvMaze,
    Deezer,
    Itunes,
    MusicQuery,
    OpenLibrary,
    MangaDex,
};

enum class MetadataMediaKind { Unknown, Movie, TvSeries, Book, Anime, Game, Music };

struct MetadataInfo {
    MetadataIdType idType = MetadataIdType::None;
    QString idValue;
    QString imdbId;
    QString tmdbId;
    QString isbn;
    QString steamAppId;
    QString bangumiId;
    QString anilistId;
    QString vndbId;
    QString doubanId;
    QString tvmazeId;
    QString deezerId;
    QString itunesId;
    QString openLibraryId;
    QString mangaDexId;
    QString artistName;
    QString musicSourceUrl;
    MetadataMediaKind mediaKind = MetadataMediaKind::Unknown;
    QString title;
    QString originalTitle;
    int year = 0;
    double rating = -1.0;
    QString posterUrl;
    QString overview;
    QStringList genres;
    QStringList searchAliases;

    [[nodiscard]] bool isValid() const noexcept {
        return idType != MetadataIdType::None || !title.isEmpty() || !imdbId.isEmpty() || !tmdbId.isEmpty() ||
               !isbn.isEmpty() || !steamAppId.isEmpty() || !bangumiId.isEmpty() || !anilistId.isEmpty() ||
               !vndbId.isEmpty() || !doubanId.isEmpty() || !tvmazeId.isEmpty() || !deezerId.isEmpty() ||
               !itunesId.isEmpty() || !openLibraryId.isEmpty() || !mangaDexId.isEmpty();
    }

    bool operator==(const MetadataInfo&) const = default;
};

} // namespace btsearcher

Q_DECLARE_METATYPE(btsearcher::MetadataIdType)
Q_DECLARE_METATYPE(btsearcher::MetadataMediaKind)
Q_DECLARE_METATYPE(btsearcher::MetadataInfo)

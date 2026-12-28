// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataCache.h"
#include "features/metadata/MetadataIdParser.h"
#include "features/metadata/MetadataJsonParsers.h"
#include "features/metadata/MetadataResolver.h"
#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"
#include "shared/storage/AppDatabase.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <QUrlQuery>

#include <gtest/gtest.h>

#include <SQLiteCpp/Statement.h>
#include <memory>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

TEST(MetadataIdParserTest, ParsesImdbIdsAndUrls) {
    const auto bare = MetadataIdParser::parse(QStringLiteral("tt0137523"));
    EXPECT_EQ(bare.type, MetadataIdType::Imdb);
    EXPECT_EQ(bare.normalizedId, QStringLiteral("tt0137523"));

    const auto prefixed = MetadataIdParser::parse(QStringLiteral("IMDB:TT1375666"));
    EXPECT_EQ(prefixed.type, MetadataIdType::Imdb);
    EXPECT_EQ(prefixed.normalizedId, QStringLiteral("tt1375666"));

    const auto url = MetadataIdParser::parse(QStringLiteral("https://www.imdb.com/title/tt0816692/?ref_=nv_sr_srsg_0"));
    EXPECT_EQ(url.type, MetadataIdType::Imdb);
    EXPECT_EQ(url.normalizedId, QStringLiteral("tt0816692"));
}

TEST(MetadataIdParserTest, ParsesTmdbMovieAndTvIdsAndUrls) {
    const auto moviePrefixed = MetadataIdParser::parse(QStringLiteral("tmdb:movie:550"));
    EXPECT_EQ(moviePrefixed.type, MetadataIdType::TmdbMovie);
    EXPECT_EQ(moviePrefixed.normalizedId, QStringLiteral("550"));

    const auto defaultMovie = MetadataIdParser::parse(QStringLiteral("tmdb:27205"));
    EXPECT_EQ(defaultMovie.type, MetadataIdType::TmdbMovie);
    EXPECT_EQ(defaultMovie.normalizedId, QStringLiteral("27205"));

    const auto tvPrefixed = MetadataIdParser::parse(QStringLiteral("tmdb:tv:1399"));
    EXPECT_EQ(tvPrefixed.type, MetadataIdType::TmdbTv);
    EXPECT_EQ(tvPrefixed.normalizedId, QStringLiteral("1399"));

    const auto movieUrl = MetadataIdParser::parse(QStringLiteral("https://www.themoviedb.org/movie/550-fight-club"));
    EXPECT_EQ(movieUrl.type, MetadataIdType::TmdbMovie);
    EXPECT_EQ(movieUrl.normalizedId, QStringLiteral("550"));

    const auto tvUrl = MetadataIdParser::parse(QStringLiteral("https://www.themoviedb.org/tv/1399-game-of-thrones"));
    EXPECT_EQ(tvUrl.type, MetadataIdType::TmdbTv);
    EXPECT_EQ(tvUrl.normalizedId, QStringLiteral("1399"));
}

TEST(MetadataIdParserTest, ParsesValidAndRejectsInvalidIsbn10AndIsbn13) {
    EXPECT_TRUE(MetadataIdParser::isValidIsbn10(QStringLiteral("0306406152")));
    EXPECT_TRUE(MetadataIdParser::isValidIsbn10(QStringLiteral("043942089X")));
    EXPECT_FALSE(MetadataIdParser::isValidIsbn10(QStringLiteral("0306406153")));

    EXPECT_TRUE(MetadataIdParser::isValidIsbn13(QStringLiteral("9780131103627")));
    EXPECT_FALSE(MetadataIdParser::isValidIsbn13(QStringLiteral("9780131103628")));

    const auto isbn13 = MetadataIdParser::parse(QStringLiteral("978-0-13-110362-7"));
    EXPECT_EQ(isbn13.type, MetadataIdType::Isbn);
    EXPECT_EQ(isbn13.normalizedId, QStringLiteral("9780131103627"));

    const auto isbn10 = MetadataIdParser::parse(QStringLiteral("ISBN: 0-306-40615-2"));
    EXPECT_EQ(isbn10.type, MetadataIdType::Isbn);
    EXPECT_EQ(isbn10.normalizedId, QStringLiteral("0306406152"));

    const auto invalidIsbn = MetadataIdParser::parse(QStringLiteral("978-0-13-110362-9"));
    EXPECT_EQ(invalidIsbn.type, MetadataIdType::None);
    EXPECT_FALSE(invalidIsbn.isValid());
}

TEST(MetadataIdParserTest, ParsesSteamAppIdAndIgnoresPlainText) {
    const auto prefixed = MetadataIdParser::parse(QStringLiteral("steam:1245620"));
    EXPECT_EQ(prefixed.type, MetadataIdType::SteamAppId);
    EXPECT_EQ(prefixed.normalizedId, QStringLiteral("1245620"));

    const auto url = MetadataIdParser::parse(QStringLiteral("https://store.steampowered.com/app/1245620/ELDEN_RING/"));
    EXPECT_EQ(url.type, MetadataIdType::SteamAppId);
    EXPECT_EQ(url.normalizedId, QStringLiteral("1245620"));

    const auto plain = MetadataIdParser::parse(QStringLiteral("Ubuntu 24.04 LTS desktop iso"));
    EXPECT_EQ(plain.type, MetadataIdType::None);
    EXPECT_FALSE(plain.isValid());
}

TEST(MetadataIdParserTest, ParsesBangumiIdsAndUrls) {
    const auto bgmPrefix = MetadataIdParser::parse(QStringLiteral("bgm:400602"));
    EXPECT_EQ(bgmPrefix.type, MetadataIdType::Bangumi);
    EXPECT_EQ(bgmPrefix.normalizedId, QStringLiteral("400602"));

    const auto bangumiPrefix = MetadataIdParser::parse(QStringLiteral("bangumi:400602"));
    EXPECT_EQ(bangumiPrefix.type, MetadataIdType::Bangumi);
    EXPECT_EQ(bangumiPrefix.normalizedId, QStringLiteral("400602"));

    const auto bgmTvPrefix = MetadataIdParser::parse(QStringLiteral("bgm.tv:400602"));
    EXPECT_EQ(bgmTvPrefix.type, MetadataIdType::Bangumi);
    EXPECT_EQ(bgmTvPrefix.normalizedId, QStringLiteral("400602"));

    const auto bgmUrl = MetadataIdParser::parse(QStringLiteral("https://bgm.tv/subject/400602"));
    EXPECT_EQ(bgmUrl.type, MetadataIdType::Bangumi);
    EXPECT_EQ(bgmUrl.normalizedId, QStringLiteral("400602"));

    const auto chiiUrl = MetadataIdParser::parse(QStringLiteral("https://chii.in/subject/400602?tab=ep"));
    EXPECT_EQ(chiiUrl.type, MetadataIdType::Bangumi);
    EXPECT_EQ(chiiUrl.normalizedId, QStringLiteral("400602"));

    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::Bangumi), QStringLiteral("Bangumi"));
}

TEST(MetadataIdParserTest, ParsesDoubanTvMazeDeezerItunesAndMusicQuery) {
    const auto doubanBare = MetadataIdParser::parse(QStringLiteral("douban:1292052"));
    EXPECT_EQ(doubanBare.type, MetadataIdType::Douban);
    EXPECT_EQ(doubanBare.normalizedId, QStringLiteral("1292052"));
    EXPECT_EQ(doubanBare.mediaKindHint, MetadataMediaKind::Unknown);
    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::Douban), QStringLiteral("Douban"));

    const auto doubanMovieUrl = MetadataIdParser::parse(QStringLiteral("https://movie.douban.com/subject/1292052/"));
    EXPECT_EQ(doubanMovieUrl.type, MetadataIdType::Douban);
    EXPECT_EQ(doubanMovieUrl.normalizedId, QStringLiteral("1292052"));
    EXPECT_EQ(doubanMovieUrl.mediaKindHint, MetadataMediaKind::Movie);

    const auto doubanBookUrl =
        MetadataIdParser::parse(QStringLiteral("https://book.douban.com/subject/2567698/?icn=index-topchart"));
    EXPECT_EQ(doubanBookUrl.type, MetadataIdType::Douban);
    EXPECT_EQ(doubanBookUrl.normalizedId, QStringLiteral("2567698"));
    EXPECT_EQ(doubanBookUrl.mediaKindHint, MetadataMediaKind::Book);

    const auto doubanBookPrefix = MetadataIdParser::parse(QStringLiteral("douban:book:2567698"));
    EXPECT_EQ(doubanBookPrefix.type, MetadataIdType::Douban);
    EXPECT_EQ(doubanBookPrefix.normalizedId, QStringLiteral("2567698"));
    EXPECT_EQ(doubanBookPrefix.mediaKindHint, MetadataMediaKind::Book);

    const auto tvmazePrefix = MetadataIdParser::parse(QStringLiteral("tvmaze:82"));
    EXPECT_EQ(tvmazePrefix.type, MetadataIdType::TvMaze);
    EXPECT_EQ(tvmazePrefix.normalizedId, QStringLiteral("82"));
    EXPECT_EQ(tvmazePrefix.mediaKindHint, MetadataMediaKind::TvSeries);
    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::TvMaze), QStringLiteral("TVMaze"));

    const auto tvmazeUrl = MetadataIdParser::parse(QStringLiteral("https://www.tvmaze.com/shows/82/game-of-thrones"));
    EXPECT_EQ(tvmazeUrl.type, MetadataIdType::TvMaze);
    EXPECT_EQ(tvmazeUrl.normalizedId, QStringLiteral("82"));

    const auto deezerAlbumPrefix = MetadataIdParser::parse(QStringLiteral("deezer:album:302127"));
    EXPECT_EQ(deezerAlbumPrefix.type, MetadataIdType::Deezer);
    EXPECT_EQ(deezerAlbumPrefix.normalizedId, QStringLiteral("album:302127"));
    EXPECT_EQ(deezerAlbumPrefix.mediaKindHint, MetadataMediaKind::Music);
    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::Deezer), QStringLiteral("Deezer"));

    const auto deezerTrackPrefix = MetadataIdParser::parse(QStringLiteral("deezer:track:3135556"));
    EXPECT_EQ(deezerTrackPrefix.type, MetadataIdType::Deezer);
    EXPECT_EQ(deezerTrackPrefix.normalizedId, QStringLiteral("track:3135556"));

    const auto deezerUrl =
        MetadataIdParser::parse(QStringLiteral("https://www.deezer.com/en/album/302127?utm_source=1"));
    EXPECT_EQ(deezerUrl.type, MetadataIdType::Deezer);
    EXPECT_EQ(deezerUrl.normalizedId, QStringLiteral("album:302127"));

    const auto deezerTrackUrl = MetadataIdParser::parse(QStringLiteral("https://deezer.com/track/3135556"));
    EXPECT_EQ(deezerTrackUrl.type, MetadataIdType::Deezer);
    EXPECT_EQ(deezerTrackUrl.normalizedId, QStringLiteral("track:3135556"));

    const auto itunesPrefix = MetadataIdParser::parse(QStringLiteral("itunes:697194953"));
    EXPECT_EQ(itunesPrefix.type, MetadataIdType::Itunes);
    EXPECT_EQ(itunesPrefix.normalizedId, QStringLiteral("697194953"));
    EXPECT_EQ(itunesPrefix.mediaKindHint, MetadataMediaKind::Music);
    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::Itunes), QStringLiteral("Apple Music"));

    const auto appleMusicUrl =
        MetadataIdParser::parse(QStringLiteral("https://music.apple.com/us/album/discovery/697194953?i=697195787"));
    EXPECT_EQ(appleMusicUrl.type, MetadataIdType::Itunes);
    EXPECT_EQ(appleMusicUrl.normalizedId, QStringLiteral("697194953"));

    const auto musicQuery = MetadataIdParser::parse(QStringLiteral("music: Daft Punk Discovery"));
    EXPECT_EQ(musicQuery.type, MetadataIdType::MusicQuery);
    EXPECT_EQ(musicQuery.normalizedId, QStringLiteral("Daft Punk Discovery"));
    EXPECT_EQ(musicQuery.mediaKindHint, MetadataMediaKind::Music);
    EXPECT_EQ(MetadataIdParser::badgeText(MetadataIdType::MusicQuery), QStringLiteral("Music"));

    const auto nonLeadingMusicColon = MetadataIdParser::parse(QStringLiteral("Best music: 2024 lossless"));
    EXPECT_EQ(nonLeadingMusicColon.type, MetadataIdType::None);
}

TEST(ReleaseMetadataParserTest, VideoQualityRankingIsStrictlyMonotonic) {
    const auto q8k = ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Demo.4320p.WEB-DL.AV1"));
    const auto q4kRemuxDv =
        ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Movie.2160p.UHD.BluRay.REMUX.DV.HEVC"));
    const auto q4kWebDl = ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Movie.2160p.WEB-DL.HDR.x265"));
    const auto q1080Br = ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Movie.1080p.BluRay.x264"));
    const auto q720 = ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Movie.720p.WEBRip.x264"));
    const auto qCam = ReleaseMetadataParser::parseVideoQuality(QStringLiteral("Movie.2024.HDCAM.x264"));

    EXPECT_GT(q8k.score, q4kRemuxDv.score);
    EXPECT_GT(q4kRemuxDv.score, q4kWebDl.score);
    EXPECT_GT(q4kWebDl.score, q1080Br.score);
    EXPECT_GT(q1080Br.score, q720.score);
    EXPECT_GT(q720.score, qCam.score);
    EXPECT_GT(qCam.score, 0);

    EXPECT_TRUE(q4kRemuxDv.label.contains(QStringLiteral("2160p")));
    EXPECT_TRUE(q4kRemuxDv.label.contains(QStringLiteral("REMUX")));
    EXPECT_TRUE(q4kRemuxDv.label.contains(QStringLiteral("DV")));
}

TEST(ReleaseMetadataParserTest, AudioQualityRankingIsStrictlyMonotonic) {
    const auto aTrueHdAtmos = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Movie.2160p.TrueHD.Atmos.7.1"));
    const auto aDtsHdMa = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Movie.1080p.DTS-HD.MA.5.1"));
    const auto aFlac = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Album.FLAC.2.0"));
    const auto aDdp51 = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Show.2160p.DDP5.1"));
    const auto aAac20 = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Clip.1080p.AAC.2.0"));
    const auto aMp3 = ReleaseMetadataParser::parseAudioQuality(QStringLiteral("Podcast.MP3"));

    EXPECT_GT(aTrueHdAtmos.score, aDtsHdMa.score);
    EXPECT_GT(aDtsHdMa.score, aFlac.score);
    EXPECT_GT(aFlac.score, aDdp51.score);
    EXPECT_GT(aDdp51.score, aAac20.score);
    EXPECT_GT(aAac20.score, aMp3.score);
    EXPECT_GT(aMp3.score, 0);
}

TEST(ReleaseMetadataParserTest, VersionExtractionNaturalSortBookFormatsAndPreservesExistingFields) {
    const QString key12 = ReleaseMetadataParser::buildVersionSortKey(QStringLiteral("v1.2"));
    const QString key110 = ReleaseMetadataParser::buildVersionSortKey(QStringLiteral("v1.10"));
    EXPECT_LT(key12, key110);

    TorrentResult book;
    book.title = QStringLiteral("Modern C++ Design 2nd Edition [EPUB PDF AZW3]");
    ReleaseMetadataParser::enrich(book);
    EXPECT_TRUE(book.version.contains(QStringLiteral("2nd Edition")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("EPUB")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("PDF")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("AZW3")));

    TorrentResult game;
    game.title = QStringLiteral("Cyberpunk 2077 v2.12 Build 123456 FitGirl Repack");
    ReleaseMetadataParser::enrich(game);
    EXPECT_TRUE(game.version.contains(QStringLiteral("v2.12")));
    EXPECT_TRUE(game.extraTags.contains(QStringLiteral("FitGirl Repack")));

    TorrentResult movie;
    movie.title = QStringLiteral("Blade Runner Director's Cut 1080p BluRay [tt9999999]");
    movie.rating = 8.6;
    movie.imdbId = QStringLiteral("tt0083658");
    ReleaseMetadataParser::enrich(movie);
    EXPECT_DOUBLE_EQ(movie.rating, 8.6);
    EXPECT_EQ(movie.imdbId, QStringLiteral("tt0083658"));
    EXPECT_TRUE(movie.version.contains(QStringLiteral("Director's Cut")));
}

TEST(ReleaseMetadataParserTest, ParsesEnglishAndRussianSizeStrings) {
    EXPECT_EQ(ReleaseMetadataParser::parseSizeToBytes(QStringLiteral("2.5 GB")), 2684354560LL);
    EXPECT_EQ(ReleaseMetadataParser::parseSizeToBytes(QStringLiteral("1.5 GiB")), 1610612736LL);
    EXPECT_EQ(ReleaseMetadataParser::parseSizeToBytes(QStringLiteral("12,5 ГБ")), 13421772800LL);
    EXPECT_EQ(ReleaseMetadataParser::parseSizeToBytes(QStringLiteral("512 МБ")), 536870912LL);
    EXPECT_EQ(ReleaseMetadataParser::parseSizeToBytes(QStringLiteral("invalid")), -1LL);
}

TEST(ReleaseMetadataParserTest, ParsesReleaseGroupAndEpisodeFromCjkFansubAndSceneTitles) {
    // 1. Real Chinese fansub with decorative month announcement (MUST NOT parse 10月 as episode 10!)
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(QStringLiteral(
            "【喵萌奶茶屋】★10月新番★[学生会也有洞 / Seitokai ni mo Ana wa Aru!][05][1080p][简日双语][招募翻译]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("喵萌奶茶屋"));
        EXPECT_EQ(ep.seasonNumber, -1);
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 5.0);
        EXPECT_DOUBLE_EQ(ep.episodeEnd, -1.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP05"));
    }

    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[悠哈璃羽字幕社][脑洞学生会 / 学生会也有洞][07][1080p][CHS]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("悠哈璃羽字幕社"));
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 7.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP07"));
    }

    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[桜都字幕组] 学生会也有洞！ / Seitokai ni mo Ana wa Aru! [09][1080p][简体内嵌]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("桜都字幕组"));
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 9.0);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP09"));
    }

    // 4. Non-group leading tag MUST be skipped -> empty releaseGroup + EP09
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[TV版&无修版] 学生会也有洞！ - EP09 [简／繁] (1080p H.264 AAC SRTx2)"));
        EXPECT_TRUE(ep.releaseGroup.isEmpty());
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 9.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP09"));
    }

    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[LoliHouse] 葬送的芙莉莲 / Sousou no Frieren - 01-28 合集 [WebRip 1080p HEVC-10bit AAC]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("LoliHouse"));
        EXPECT_TRUE(ep.isBatch);
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 1.0);
        EXPECT_DOUBLE_EQ(ep.episodeEnd, 28.0);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP01-28"));
    }

    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("Game.of.Thrones.S01E10.2160p.UHD.BluRay.x265-SCOTLUHD"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("SCOTLUHD"));
        EXPECT_EQ(ep.seasonNumber, 1);
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 10.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("S01E10"));
    }

    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[SubsPlease] Sousou no Frieren - 12.5v2 (1080p)"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("SubsPlease"));
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 12.5);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP12.5"));
    }

    // 8. Movie without episode (MUST NOT treat year 2024 or resolution 2160 as episode!)
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("Dune.Part.Two.2024.2160p.UHD.BluRay.REMUX.DV-Framestor"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("Framestor"));
        EXPECT_EQ(ep.seasonNumber, -1);
        EXPECT_LT(ep.episodeNumber, 0.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_TRUE(ep.episodeLabel.isEmpty());
    }

    {
        const auto sRange = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("Breaking.Bad.S02E01-E13.1080p.BluRay.x264-GROUP"));
        EXPECT_EQ(sRange.releaseGroup, QStringLiteral("GROUP"));
        EXPECT_EQ(sRange.seasonNumber, 2);
        EXPECT_DOUBLE_EQ(sRange.episodeNumber, 1.0);
        EXPECT_DOUBLE_EQ(sRange.episodeEnd, 13.0);
        EXPECT_TRUE(sRange.isBatch);
        EXPECT_EQ(sRange.episodeLabel, QStringLiteral("S02E01-13"));

        const auto zhEp = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[10月新番][幻樱字幕组] 某科学的超电磁炮 第14话 [1080P][MP4]"));
        EXPECT_EQ(zhEp.releaseGroup, QStringLiteral("幻樱字幕组"));
        EXPECT_DOUBLE_EQ(zhEp.episodeNumber, 14.0);
        EXPECT_EQ(zhEp.episodeLabel, QStringLiteral("EP14"));

        const auto ova = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[VCB-Studio] Violet Evergarden [OVA][Ma10p_1080p]"));
        EXPECT_EQ(ova.releaseGroup, QStringLiteral("VCB-Studio"));
        EXPECT_EQ(ova.episodeLabel, QStringLiteral("OVA"));

        const auto sp =
            ReleaseMetadataParser::parseReleaseGroupAndEpisode(QStringLiteral("[Snow-Raws] Anime Title SP1 [1080p]"));
        EXPECT_EQ(sp.releaseGroup, QStringLiteral("Snow-Raws"));
        EXPECT_EQ(sp.episodeLabel, QStringLiteral("SP01"));

        const auto batchOnly = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[VCB-Studio] Steins;Gate 全集 [BDRip 1080p]"));
        EXPECT_EQ(batchOnly.releaseGroup, QStringLiteral("VCB-Studio"));
        EXPECT_TRUE(batchOnly.isBatch);
        EXPECT_EQ(batchOnly.episodeLabel, QStringLiteral("Batch"));
    }

    {
        TorrentResult res;
        res.title = QStringLiteral("[桜都字幕组] 学生会也有洞！ / Seitokai ni mo Ana wa Aru! [09][1080p][简体内嵌]");
        ReleaseMetadataParser::enrich(res);
        EXPECT_EQ(res.releaseGroup, QStringLiteral("桜都字幕组"));
        EXPECT_DOUBLE_EQ(res.episodeNumber, 9.0);
        EXPECT_EQ(res.episodeLabel, QStringLiteral("EP09"));

        TorrentResult prefilled;
        prefilled.title = QStringLiteral("[桜都字幕组] 学生会也有洞！ [09][1080p]");
        prefilled.releaseGroup = QStringLiteral("CustomGroup");
        prefilled.episodeNumber = 10.0;
        prefilled.episodeLabel = QStringLiteral("EP10");
        ReleaseMetadataParser::enrich(prefilled);
        EXPECT_EQ(prefilled.releaseGroup, QStringLiteral("CustomGroup"));
        EXPECT_DOUBLE_EQ(prefilled.episodeNumber, 10.0);
        EXPECT_EQ(prefilled.episodeLabel, QStringLiteral("EP10"));
    }
}

TEST(MetadataResolverTest, ParsesAllOfflineApiFixtures) {
    const auto tmdbMovie = MetadataJsonParsers::parseTmdbMovieJson(loadFixtureBytes(QStringLiteral("tmdb_movie.json")));
    ASSERT_TRUE(tmdbMovie.has_value()) << tmdbMovie.error().toStdString();
    EXPECT_EQ(tmdbMovie->idType, MetadataIdType::TmdbMovie);
    EXPECT_EQ(tmdbMovie->mediaKind, MetadataMediaKind::Movie);
    EXPECT_EQ(tmdbMovie->tmdbId, QStringLiteral("550"));
    EXPECT_EQ(tmdbMovie->imdbId, QStringLiteral("tt0137523"));
    EXPECT_EQ(tmdbMovie->title, QStringLiteral("Fight Club"));
    EXPECT_EQ(tmdbMovie->year, 1999);
    EXPECT_NEAR(tmdbMovie->rating, 8.438, 1e-3);
    EXPECT_TRUE(tmdbMovie->posterUrl.startsWith(QStringLiteral("https://image.tmdb.org/")));

    const auto tmdbTv = MetadataJsonParsers::parseTmdbTvJson(loadFixtureBytes(QStringLiteral("tmdb_tv.json")));
    ASSERT_TRUE(tmdbTv.has_value()) << tmdbTv.error().toStdString();
    EXPECT_EQ(tmdbTv->idType, MetadataIdType::TmdbTv);
    EXPECT_EQ(tmdbTv->mediaKind, MetadataMediaKind::TvSeries);
    EXPECT_EQ(tmdbTv->tmdbId, QStringLiteral("1399"));
    EXPECT_EQ(tmdbTv->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tmdbTv->title, QStringLiteral("Game of Thrones"));
    EXPECT_EQ(tmdbTv->year, 2011);

    const auto tmdbFind = MetadataJsonParsers::parseTmdbFindJson(loadFixtureBytes(QStringLiteral("tmdb_find.json")),
                                                                 QStringLiteral("tt1375666"));
    ASSERT_TRUE(tmdbFind.has_value()) << tmdbFind.error().toStdString();
    EXPECT_EQ(tmdbFind->idType, MetadataIdType::Imdb);
    EXPECT_EQ(tmdbFind->imdbId, QStringLiteral("tt1375666"));
    EXPECT_EQ(tmdbFind->tmdbId, QStringLiteral("27205"));
    EXPECT_EQ(tmdbFind->title, QStringLiteral("Inception"));
    EXPECT_EQ(tmdbFind->year, 2010);

    const auto omdb = MetadataJsonParsers::parseOmdbJson(loadFixtureBytes(QStringLiteral("omdb_movie.json")));
    ASSERT_TRUE(omdb.has_value()) << omdb.error().toStdString();
    EXPECT_EQ(omdb->imdbId, QStringLiteral("tt0133093"));
    EXPECT_EQ(omdb->title, QStringLiteral("The Matrix"));
    EXPECT_EQ(omdb->year, 1999);
    EXPECT_DOUBLE_EQ(omdb->rating, 8.7);
    EXPECT_EQ(omdb->genres.size(), 2);

    const auto imdbSugg = MetadataJsonParsers::parseImdbSuggestionJson(
        loadFixtureBytes(QStringLiteral("imdb_suggestion.json")), QStringLiteral("tt0816692"));
    ASSERT_TRUE(imdbSugg.has_value()) << imdbSugg.error().toStdString();
    EXPECT_EQ(imdbSugg->imdbId, QStringLiteral("tt0816692"));
    EXPECT_EQ(imdbSugg->title, QStringLiteral("Interstellar"));
    EXPECT_EQ(imdbSugg->year, 2014);

    const auto book = MetadataJsonParsers::parseOpenLibraryJson(
        loadFixtureBytes(QStringLiteral("openlibrary_isbn.json")), QStringLiteral("9780131103627"));
    ASSERT_TRUE(book.has_value()) << book.error().toStdString();
    EXPECT_EQ(book->idType, MetadataIdType::Isbn);
    EXPECT_EQ(book->mediaKind, MetadataMediaKind::Book);
    EXPECT_EQ(book->isbn, QStringLiteral("9780131103627"));
    EXPECT_EQ(book->title, QStringLiteral("The C Programming Language"));
    EXPECT_EQ(book->year, 1988);
    EXPECT_FALSE(book->posterUrl.isEmpty());

    const auto steam = MetadataJsonParsers::parseSteamAppDetailsJson(
        loadFixtureBytes(QStringLiteral("steam_appdetails.json")), QStringLiteral("1245620"));
    ASSERT_TRUE(steam.has_value()) << steam.error().toStdString();
    EXPECT_EQ(steam->idType, MetadataIdType::SteamAppId);
    EXPECT_EQ(steam->mediaKind, MetadataMediaKind::Game);
    EXPECT_EQ(steam->steamAppId, QStringLiteral("1245620"));
    EXPECT_EQ(steam->title, QStringLiteral("ELDEN RING"));
    EXPECT_EQ(steam->year, 2022);
    EXPECT_DOUBLE_EQ(steam->rating, 9.4);

    const auto bgm = MetadataJsonParsers::parseBangumiSubjectJson(
        loadFixtureBytes(QStringLiteral("bangumi_subject.json")), QStringLiteral("400602"));
    ASSERT_TRUE(bgm.has_value()) << bgm.error().toStdString();
    EXPECT_EQ(bgm->idType, MetadataIdType::Bangumi);
    EXPECT_EQ(bgm->mediaKind, MetadataMediaKind::Anime);
    EXPECT_EQ(bgm->bangumiId, QStringLiteral("400602"));
    EXPECT_EQ(bgm->title, QStringLiteral("葬送的芙莉莲"));
    EXPECT_EQ(bgm->originalTitle, QStringLiteral("葬送のフリーレン"));
    EXPECT_EQ(bgm->year, 2023);
    EXPECT_DOUBLE_EQ(bgm->rating, 8.6);
    EXPECT_EQ(bgm->posterUrl, QStringLiteral("https://lain.bgm.tv/pic/cover/c/13/c5/400602_ZI8Y9.jpg"));

    const auto anilistId =
        MetadataIdParser::parse(QStringLiteral("https://anilist.co/anime/154587/Sousou-no-Frieren/"));
    EXPECT_EQ(anilistId.type, MetadataIdType::AniList);
    EXPECT_EQ(anilistId.normalizedId, QStringLiteral("154587"));
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("anilist:manga:105398")).normalizedId, QStringLiteral("105398"));

    const auto anilist = MetadataJsonParsers::parseAniListGraphQlJson(
        loadFixtureBytes(QStringLiteral("anilist_media.json")), QStringLiteral("154587"));
    ASSERT_TRUE(anilist.has_value()) << anilist.error().toStdString();
    EXPECT_EQ(anilist->idType, MetadataIdType::AniList);
    EXPECT_EQ(anilist->anilistId, QStringLiteral("154587"));
    EXPECT_EQ(anilist->title, QStringLiteral("Frieren: Beyond Journey's End"));
    EXPECT_EQ(anilist->year, 2023);
    EXPECT_DOUBLE_EQ(anilist->rating, 9.1);
    EXPECT_TRUE(anilist->searchAliases.contains(QStringLiteral("Sousou no Frieren")));

    const auto vndbId = MetadataIdParser::parse(QStringLiteral("https://vndb.org/v17"));
    EXPECT_EQ(vndbId.type, MetadataIdType::Vndb);
    EXPECT_EQ(vndbId.normalizedId, QStringLiteral("v17"));
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("vndb:17")).normalizedId, QStringLiteral("v17"));

    const auto vndb =
        MetadataJsonParsers::parseVndbJson(loadFixtureBytes(QStringLiteral("vndb_vn.json")), QStringLiteral("v17"));
    ASSERT_TRUE(vndb.has_value()) << vndb.error().toStdString();
    EXPECT_EQ(vndb->idType, MetadataIdType::Vndb);
    EXPECT_EQ(vndb->vndbId, QStringLiteral("v17"));
    EXPECT_EQ(vndb->title, QStringLiteral("Ever17 -the out of infinity-"));
    EXPECT_EQ(vndb->year, 2002);
    EXPECT_NEAR(vndb->rating, 8.62, 1e-3);
    EXPECT_FALSE(vndb->overview.contains(QStringLiteral("[b]")));
    EXPECT_TRUE(bgm->overview.contains(QStringLiteral("芙莉莲")));
    EXPECT_EQ(bgm->genres.size(), 6);
    EXPECT_TRUE(bgm->searchAliases.contains(QStringLiteral("葬送的芙莉莲")));
    EXPECT_TRUE(bgm->searchAliases.contains(QStringLiteral("葬送のフリーレン")));
    EXPECT_TRUE(bgm->searchAliases.contains(QStringLiteral("Frieren: Beyond Journey's End")));
    EXPECT_TRUE(bgm->searchAliases.contains(QStringLiteral("Sousou no Frieren")));
}

TEST(MetadataJsonParsersTest, ParsesWikidataDoubanAndKeylessTmdbFixtures) {
    const auto doubanFilm = MetadataJsonParsers::parseWikidataSparqlJson(
        loadFixtureBytes(QStringLiteral("wikidata_douban_film.json")), MetadataIdType::Douban,
        QStringLiteral("1292052"), MetadataMediaKind::Movie);
    ASSERT_TRUE(doubanFilm.has_value()) << doubanFilm.error().toStdString();
    EXPECT_EQ(doubanFilm->idType, MetadataIdType::Douban);
    EXPECT_EQ(doubanFilm->mediaKind, MetadataMediaKind::Movie);
    EXPECT_EQ(doubanFilm->doubanId, QStringLiteral("1292052"));
    EXPECT_EQ(doubanFilm->imdbId, QStringLiteral("tt0111161"));
    EXPECT_EQ(doubanFilm->tmdbId, QStringLiteral("278"));
    EXPECT_EQ(doubanFilm->title, QStringLiteral("肖申克的救赎"));
    EXPECT_EQ(doubanFilm->originalTitle, QStringLiteral("The Shawshank Redemption"));
    EXPECT_EQ(doubanFilm->year, 1994);
    EXPECT_TRUE(doubanFilm->searchAliases.contains(QStringLiteral("肖申克的救赎")));
    EXPECT_TRUE(doubanFilm->searchAliases.contains(QStringLiteral("The Shawshank Redemption")));
    EXPECT_TRUE(doubanFilm->searchAliases.contains(QStringLiteral("月黑高飛")));

    const auto doubanBook = MetadataJsonParsers::parseWikidataSparqlJson(
        loadFixtureBytes(QStringLiteral("wikidata_douban_book.json")), MetadataIdType::Douban,
        QStringLiteral("2567698"), MetadataMediaKind::Book);
    ASSERT_TRUE(doubanBook.has_value()) << doubanBook.error().toStdString();
    EXPECT_EQ(doubanBook->idType, MetadataIdType::Douban);
    EXPECT_EQ(doubanBook->mediaKind, MetadataMediaKind::Book);
    EXPECT_EQ(doubanBook->doubanId, QStringLiteral("2567698"));
    EXPECT_EQ(doubanBook->isbn, QStringLiteral("9787536692930"));
    EXPECT_EQ(doubanBook->title, QStringLiteral("三体"));
    EXPECT_EQ(doubanBook->year, 2008);
    EXPECT_TRUE(doubanBook->searchAliases.contains(QStringLiteral("The Three-Body Problem")));
    EXPECT_TRUE(doubanBook->searchAliases.contains(QStringLiteral("地球往事")));

    const auto tmdbTv = MetadataJsonParsers::parseWikidataSparqlJson(
        loadFixtureBytes(QStringLiteral("wikidata_tmdb_tv.json")), MetadataIdType::TmdbTv, QStringLiteral("1399"),
        MetadataMediaKind::TvSeries);
    ASSERT_TRUE(tmdbTv.has_value()) << tmdbTv.error().toStdString();
    EXPECT_EQ(tmdbTv->idType, MetadataIdType::TmdbTv);
    EXPECT_EQ(tmdbTv->mediaKind, MetadataMediaKind::TvSeries);
    EXPECT_EQ(tmdbTv->tmdbId, QStringLiteral("1399"));
    EXPECT_EQ(tmdbTv->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tmdbTv->title, QStringLiteral("Game of Thrones"));
    EXPECT_EQ(tmdbTv->year, 2011);
    EXPECT_TRUE(tmdbTv->searchAliases.contains(QStringLiteral("权力的游戏")));
    EXPECT_TRUE(tmdbTv->searchAliases.contains(QStringLiteral("冰与火之歌")));

    const auto emptyBindings = MetadataJsonParsers::parseWikidataSparqlJson(
        QByteArrayLiteral(R"({"results":{"bindings":[]}})"), MetadataIdType::Douban, QStringLiteral("9999999"));
    EXPECT_FALSE(emptyBindings.has_value());
}

TEST(MetadataJsonParsersTest, ParsesTvMazeDeezerAndItunesFixtures) {
    const auto tvmaze = MetadataJsonParsers::parseTvMazeShowJson(loadFixtureBytes(QStringLiteral("tvmaze_show.json")),
                                                                 QStringLiteral("82"));
    ASSERT_TRUE(tvmaze.has_value()) << tvmaze.error().toStdString();
    EXPECT_EQ(tvmaze->idType, MetadataIdType::TvMaze);
    EXPECT_EQ(tvmaze->mediaKind, MetadataMediaKind::TvSeries);
    EXPECT_EQ(tvmaze->tvmazeId, QStringLiteral("82"));
    EXPECT_EQ(tvmaze->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tvmaze->title, QStringLiteral("Game of Thrones"));
    EXPECT_EQ(tvmaze->year, 2011);
    EXPECT_NEAR(tvmaze->rating, 8.9, 1e-3);
    EXPECT_EQ(tvmaze->genres.size(), 3);
    EXPECT_FALSE(tvmaze->overview.contains(QStringLiteral("<p>")));
    EXPECT_FALSE(tvmaze->overview.contains(QStringLiteral("<b>")));
    EXPECT_TRUE(tvmaze->overview.contains(QStringLiteral("A Song of Ice and Fire")));

    const auto deezerAlbum = MetadataJsonParsers::parseDeezerAlbumJson(
        loadFixtureBytes(QStringLiteral("deezer_album.json")), QStringLiteral("album:302127"));
    ASSERT_TRUE(deezerAlbum.has_value()) << deezerAlbum.error().toStdString();
    EXPECT_EQ(deezerAlbum->idType, MetadataIdType::Deezer);
    EXPECT_EQ(deezerAlbum->mediaKind, MetadataMediaKind::Music);
    EXPECT_EQ(deezerAlbum->deezerId, QStringLiteral("album:302127"));
    EXPECT_EQ(deezerAlbum->artistName, QStringLiteral("Daft Punk"));
    EXPECT_EQ(deezerAlbum->title, QStringLiteral("Daft Punk - Discovery"));
    EXPECT_EQ(deezerAlbum->originalTitle, QStringLiteral("Discovery"));
    EXPECT_EQ(deezerAlbum->year, 2001);
    EXPECT_EQ(deezerAlbum->musicSourceUrl, QStringLiteral("https://www.deezer.com/album/302127"));
    EXPECT_TRUE(deezerAlbum->genres.contains(QStringLiteral("Electro")));
    EXPECT_TRUE(deezerAlbum->searchAliases.contains(QStringLiteral("Daft Punk Discovery")));
    EXPECT_TRUE(deezerAlbum->searchAliases.contains(QStringLiteral("Discovery")));

    const auto deezerTrack = MetadataJsonParsers::parseDeezerTrackJson(
        loadFixtureBytes(QStringLiteral("deezer_track.json")), QStringLiteral("track:3135556"));
    ASSERT_TRUE(deezerTrack.has_value()) << deezerTrack.error().toStdString();
    EXPECT_EQ(deezerTrack->idType, MetadataIdType::Deezer);
    EXPECT_EQ(deezerTrack->mediaKind, MetadataMediaKind::Music);
    EXPECT_EQ(deezerTrack->deezerId, QStringLiteral("track:3135556"));
    EXPECT_EQ(deezerTrack->artistName, QStringLiteral("Daft Punk"));
    EXPECT_EQ(deezerTrack->title, QStringLiteral("Daft Punk - Harder, Better, Faster, Stronger"));
    EXPECT_EQ(deezerTrack->originalTitle, QStringLiteral("Discovery"));
    EXPECT_EQ(deezerTrack->year, 2001);
    EXPECT_TRUE(deezerTrack->searchAliases.contains(QStringLiteral("Daft Punk Harder, Better, Faster, Stronger")));
    EXPECT_TRUE(deezerTrack->searchAliases.contains(QStringLiteral("Daft Punk Discovery")));
    EXPECT_TRUE(deezerTrack->searchAliases.contains(QStringLiteral("Discovery")));

    const auto deezerErr = MetadataJsonParsers::parseDeezerAlbumJson(
        QByteArrayLiteral(R"({"error":{"type":"DataException","message":"no data","code":800}})"));
    EXPECT_FALSE(deezerErr.has_value());

    const auto itunesLookup = MetadataJsonParsers::parseItunesJson(
        loadFixtureBytes(QStringLiteral("itunes_album.json")), MetadataIdType::Itunes, QStringLiteral("697194953"));
    ASSERT_TRUE(itunesLookup.has_value()) << itunesLookup.error().toStdString();
    EXPECT_EQ(itunesLookup->idType, MetadataIdType::Itunes);
    EXPECT_EQ(itunesLookup->mediaKind, MetadataMediaKind::Music);
    EXPECT_EQ(itunesLookup->itunesId, QStringLiteral("697194953"));
    EXPECT_EQ(itunesLookup->artistName, QStringLiteral("Daft Punk"));
    EXPECT_EQ(itunesLookup->title, QStringLiteral("Daft Punk - Discovery"));
    EXPECT_EQ(itunesLookup->originalTitle, QStringLiteral("Discovery"));
    EXPECT_EQ(itunesLookup->year, 2001);
    EXPECT_TRUE(itunesLookup->posterUrl.contains(QStringLiteral("600x600bb")));
    EXPECT_TRUE(itunesLookup->genres.contains(QStringLiteral("Dance")));
    EXPECT_TRUE(itunesLookup->searchAliases.contains(QStringLiteral("Daft Punk Discovery")));

    const auto itunesQuery =
        MetadataJsonParsers::parseItunesJson(loadFixtureBytes(QStringLiteral("itunes_album.json")),
                                             MetadataIdType::MusicQuery, QStringLiteral("Daft Punk Discovery"));
    ASSERT_TRUE(itunesQuery.has_value()) << itunesQuery.error().toStdString();
    EXPECT_EQ(itunesQuery->idType, MetadataIdType::MusicQuery);
    EXPECT_EQ(itunesQuery->idValue, QStringLiteral("Daft Punk Discovery"));
    EXPECT_EQ(itunesQuery->itunesId, QStringLiteral("697194953"));

    const auto itunesEmpty =
        MetadataJsonParsers::parseItunesJson(QByteArrayLiteral(R"({"resultCount":0,"results":[]})"));
    EXPECT_FALSE(itunesEmpty.has_value());
}

TEST(MetadataResolverTest, SqliteCacheRoundtripAndClear) {
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());

    HttpClient http;
    MetadataResolver resolver(http, db);

    const ParsedMetadataId id{MetadataIdType::Imdb, QStringLiteral("tt0137523"), QStringLiteral("tt0137523")};
    const QString key = MetadataResolver::makeCacheKey(id);
    EXPECT_EQ(key, QStringLiteral("imdb:tt0137523"));
    EXPECT_FALSE(resolver.loadFromCache(key).has_value());

    MetadataInfo info;
    info.idType = MetadataIdType::Imdb;
    info.idValue = QStringLiteral("tt0137523");
    info.imdbId = QStringLiteral("tt0137523");
    info.tmdbId = QStringLiteral("550");
    info.title = QStringLiteral("Fight Club");
    info.year = 1999;
    info.rating = 8.4;
    info.genres = {QStringLiteral("Drama")};
    info.searchAliases = {QStringLiteral("Fight Club")};

    EXPECT_TRUE(resolver.saveToCache(key, info));
    const auto loaded = resolver.loadFromCache(key);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(*loaded, info);

    const ParsedMetadataId bgmId{MetadataIdType::Bangumi, QStringLiteral("400602"), QStringLiteral("bgm:400602")};
    const QString bgmKey = MetadataResolver::makeCacheKey(bgmId);
    EXPECT_EQ(bgmKey, QStringLiteral("bangumi:400602"));

    MetadataInfo bgmInfo;
    bgmInfo.idType = MetadataIdType::Bangumi;
    bgmInfo.idValue = QStringLiteral("400602");
    bgmInfo.bangumiId = QStringLiteral("400602");
    bgmInfo.title = QStringLiteral("葬送的芙莉莲");
    bgmInfo.originalTitle = QStringLiteral("葬送のフリーレン");
    bgmInfo.year = 2023;
    bgmInfo.rating = 8.6;
    bgmInfo.searchAliases = {QStringLiteral("葬送的芙莉莲"), QStringLiteral("Sousou no Frieren")};

    EXPECT_TRUE(resolver.saveToCache(bgmKey, bgmInfo));
    const auto loadedBgm = resolver.loadFromCache(bgmKey);
    ASSERT_TRUE(loadedBgm.has_value());
    EXPECT_EQ(*loadedBgm, bgmInfo);
    EXPECT_EQ(loadedBgm->bangumiId, QStringLiteral("400602"));

    EXPECT_TRUE(resolver.clearCache());
    EXPECT_FALSE(resolver.loadFromCache(key).has_value());
    EXPECT_FALSE(resolver.loadFromCache(bgmKey).has_value());
}

TEST(MetadataCacheTest, EnforcesTtlExpiryPrunesExpiredRowsAndRoundtripsNewFields) {
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());

    MetadataCache cache(db);

    const ParsedMetadataId doubanFilmId{MetadataIdType::Douban, QStringLiteral("1292052"),
                                        QStringLiteral("movie.douban.com/subject/1292052"), MetadataMediaKind::Movie};
    const ParsedMetadataId doubanBookId{MetadataIdType::Douban, QStringLiteral("1292052"),
                                        QStringLiteral("book.douban.com/subject/1292052"), MetadataMediaKind::Book};
    EXPECT_NE(MetadataCache::makeCacheKey(doubanFilmId), MetadataCache::makeCacheKey(doubanBookId));

    MetadataInfo musicInfo;
    musicInfo.idType = MetadataIdType::Deezer;
    musicInfo.idValue = QStringLiteral("album:302127");
    musicInfo.deezerId = QStringLiteral("album:302127");
    musicInfo.artistName = QStringLiteral("Daft Punk");
    musicInfo.musicSourceUrl = QStringLiteral("https://www.deezer.com/album/302127");
    musicInfo.mediaKind = MetadataMediaKind::Music;
    musicInfo.title = QStringLiteral("Daft Punk - Discovery");
    musicInfo.originalTitle = QStringLiteral("Discovery");
    musicInfo.year = 2001;
    musicInfo.searchAliases = {QStringLiteral("Daft Punk Discovery"), QStringLiteral("Discovery")};

    const QString freshKey = QStringLiteral("deezer:album:302127");
    ASSERT_TRUE(cache.save(freshKey, musicInfo, 7));
    const auto loadedFresh = cache.load(freshKey);
    ASSERT_TRUE(loadedFresh.has_value());
    EXPECT_EQ(*loadedFresh, musicInfo);

    MetadataInfo expiredInfo;
    expiredInfo.idType = MetadataIdType::TvMaze;
    expiredInfo.idValue = QStringLiteral("82");
    expiredInfo.tvmazeId = QStringLiteral("82");
    expiredInfo.mediaKind = MetadataMediaKind::TvSeries;
    expiredInfo.title = QStringLiteral("Game of Thrones");

    const QString expiredKey = QStringLiteral("tvmaze:82");
    ASSERT_TRUE(cache.save(expiredKey, expiredInfo, -1));
    EXPECT_FALSE(cache.load(expiredKey).has_value());

    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("554779")).type, MetadataIdType::Bangumi);
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("554779")).normalizedId, QStringLiteral("554779"));
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("1245620"), Category::Games).type, MetadataIdType::SteamAppId);
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("2024")).type, MetadataIdType::None);

    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("https://openlibrary.org/works/OL45883W")).type,
              MetadataIdType::OpenLibrary);
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("openlibrary:OL45883W")).normalizedId, QStringLiteral("OL45883W"));
    const auto mdParsed = MetadataIdParser::parse(
        QStringLiteral("https://mangadex.org/title/64a93898-3c15-4285-b304-3f23a6d491c4/frieren"));
    EXPECT_EQ(mdParsed.type, MetadataIdType::MangaDex);
    EXPECT_EQ(mdParsed.normalizedId, QStringLiteral("64a93898-3c15-4285-b304-3f23a6d491c4"));

    const QByteArray olJson = R"({"key":"/works/OL45883W","title":"Dune","covers":[12345],"subjects":["Sci-Fi"]})";
    const auto olInfo = MetadataJsonParsers::parseOpenLibraryWorkJson(olJson, QStringLiteral("OL45883W"));
    ASSERT_TRUE(olInfo.has_value());
    EXPECT_EQ(olInfo->title, QStringLiteral("Dune"));
    EXPECT_EQ(olInfo->openLibraryId, QStringLiteral("OL45883W"));

    const QByteArray mdJson = R"({
        "data": {
            "id": "64a93898-3c15-4285-b304-3f23a6d491c4",
            "attributes": {
                "title": {"en": "Frieren: Beyond Journey's End"},
                "altTitles": [{"ja": "葬送のフリーレン"}, {"zh": "葬送的芙莉莲"}],
                "year": 2020
            }
        }
    })";
    const auto mdInfo = MetadataJsonParsers::parseMangaDexJson(mdJson);
    ASSERT_TRUE(mdInfo.has_value());
    EXPECT_EQ(mdInfo->title, QStringLiteral("Frieren: Beyond Journey's End"));
    EXPECT_EQ(mdInfo->originalTitle, QStringLiteral("葬送のフリーレン"));
    EXPECT_TRUE(mdInfo->searchAliases.contains(QStringLiteral("葬送的芙莉莲")));

    SQLite::Statement countQuery(db.database(), "SELECT COUNT(*) FROM metadata_cache WHERE cache_key = ?");
    countQuery.bind(1, expiredKey.toStdString());
    ASSERT_TRUE(countQuery.executeStep());
    EXPECT_EQ(countQuery.getColumn(0).getInt(), 0);
}

TEST(MetadataResolverAsyncTest, ResolvesDoubanKeylessTmdbTvMazeAndMusicViaMockTransport) {
    AppDatabase db;
    ASSERT_TRUE(db.open(QStringLiteral(":memory:")).has_value());

    HttpClient http;
    int requestCount = 0;
    QStringList requestedUrls;

    http.setMockTransport([&](const QUrl& url, const RequestOptions& opts) -> std::optional<HttpResponse> {
        ++requestCount;
        requestedUrls.append(url.toString());

        HttpResponse resp;
        resp.statusCode = 200;
        resp.finalUrl = url;

        if (url.host() == QLatin1String("query.wikidata.org")) {
            EXPECT_EQ(opts.headers.value("Accept"), QByteArray("application/sparql-results+json"));
            const QString sparql = QUrlQuery(url).queryItemValue(QStringLiteral("query"), QUrl::FullyDecoded);
            if (sparql.contains(QStringLiteral("wdt:P4529 \"1292052\""))) {
                resp.body = loadFixtureBytes(QStringLiteral("wikidata_douban_film.json"));
                return resp;
            }
            if (sparql.contains(QStringLiteral("wdt:P4983 \"1399\""))) {
                resp.body = loadFixtureBytes(QStringLiteral("wikidata_tmdb_tv.json"));
                return resp;
            }
            resp.statusCode = 404;
            return resp;
        }
        if (url.host() == QLatin1String("api.themoviedb.org") && url.path() == QLatin1String("/3/movie/550")) {
            resp.body = loadFixtureBytes(QStringLiteral("tmdb_movie.json"));
            return resp;
        }
        if (url.host() == QLatin1String("api.tvmaze.com") && url.path() == QLatin1String("/shows/82")) {
            resp.body = loadFixtureBytes(QStringLiteral("tvmaze_show.json"));
            return resp;
        }
        if (url.host() == QLatin1String("api.deezer.com") && url.path() == QLatin1String("/album/302127")) {
            resp.body = loadFixtureBytes(QStringLiteral("deezer_album.json"));
            return resp;
        }
        if (url.host() == QLatin1String("api.deezer.com") && url.path() == QLatin1String("/track/3135556")) {
            resp.body = loadFixtureBytes(QStringLiteral("deezer_track.json"));
            return resp;
        }
        if (url.host() == QLatin1String("itunes.apple.com") &&
            (url.path() == QLatin1String("/lookup") || url.path() == QLatin1String("/search"))) {
            resp.body = loadFixtureBytes(QStringLiteral("itunes_album.json"));
            return resp;
        }
        resp.statusCode = 500;
        return resp;
    });

    MetadataResolver resolver(http, db);

    auto resolveSync = [&](const ParsedMetadataId& parsed, const QString& tmdbKey = {},
                           const QString& omdbKey = {}) -> std::expected<MetadataInfo, QString> {
        QEventLoop loop;
        QObject guard;
        std::optional<std::expected<MetadataInfo, QString>> outcome;
        resolver.resolve(parsed, tmdbKey, omdbKey, &guard, [&](std::expected<MetadataInfo, QString> res) {
            outcome = std::move(res);
            loop.quit();
        });
        if (!outcome.has_value()) {
            QTimer::singleShot(2000, &loop, &QEventLoop::quit);
            loop.exec();
        }
        EXPECT_TRUE(outcome.has_value());
        return outcome.value_or(std::unexpected(QStringLiteral("Timed out")));
    };

    // 1. Douban movie -> Wikidata SPARQL + SQLite cache hit on second call
    const auto doubanParsed = MetadataIdParser::parse(QStringLiteral("https://movie.douban.com/subject/1292052/"));
    const auto doubanRes = resolveSync(doubanParsed);
    ASSERT_TRUE(doubanRes.has_value()) << doubanRes.error().toStdString();
    EXPECT_EQ(doubanRes->imdbId, QStringLiteral("tt0111161"));
    EXPECT_EQ(doubanRes->title, QStringLiteral("肖申克的救赎"));
    EXPECT_EQ(requestCount, 1);

    const auto doubanCached = resolveSync(doubanParsed);
    ASSERT_TRUE(doubanCached.has_value());
    EXPECT_EQ(*doubanCached, *doubanRes);
    EXPECT_EQ(requestCount, 1);

    // 2. Keyless TMDb TV -> Wikidata SPARQL bridge (no TMDb API key!)
    const auto tmdbTvParsed =
        MetadataIdParser::parse(QStringLiteral("https://www.themoviedb.org/tv/1399-game-of-thrones"));
    const auto tmdbTvRes = resolveSync(tmdbTvParsed, QString(), QString());
    ASSERT_TRUE(tmdbTvRes.has_value()) << tmdbTvRes.error().toStdString();
    EXPECT_EQ(tmdbTvRes->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tmdbTvRes->mediaKind, MetadataMediaKind::TvSeries);
    EXPECT_TRUE(tmdbTvRes->searchAliases.contains(QStringLiteral("权力的游戏")));

    // 3. Keyed TMDb Movie -> direct TMDb v3 API
    const auto tmdbMovieParsed = MetadataIdParser::parse(QStringLiteral("tmdb:movie:550"));
    const auto tmdbMovieRes = resolveSync(tmdbMovieParsed, QStringLiteral("dummy_tmdb_key"));
    ASSERT_TRUE(tmdbMovieRes.has_value()) << tmdbMovieRes.error().toStdString();
    EXPECT_EQ(tmdbMovieRes->title, QStringLiteral("Fight Club"));
    EXPECT_EQ(tmdbMovieRes->imdbId, QStringLiteral("tt0137523"));

    // 4. TVMaze
    const auto tvmazeRes = resolveSync(MetadataIdParser::parse(QStringLiteral("tvmaze:82")));
    ASSERT_TRUE(tvmazeRes.has_value()) << tvmazeRes.error().toStdString();
    EXPECT_EQ(tvmazeRes->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tvmazeRes->mediaKind, MetadataMediaKind::TvSeries);

    // 5. Deezer Album & Track
    const auto deezerAlbumRes = resolveSync(MetadataIdParser::parse(QStringLiteral("deezer:album:302127")));
    ASSERT_TRUE(deezerAlbumRes.has_value()) << deezerAlbumRes.error().toStdString();
    EXPECT_EQ(deezerAlbumRes->title, QStringLiteral("Daft Punk - Discovery"));
    EXPECT_EQ(deezerAlbumRes->mediaKind, MetadataMediaKind::Music);

    const auto deezerTrackRes = resolveSync(MetadataIdParser::parse(QStringLiteral("deezer:track:3135556")));
    ASSERT_TRUE(deezerTrackRes.has_value()) << deezerTrackRes.error().toStdString();
    EXPECT_EQ(deezerTrackRes->artistName, QStringLiteral("Daft Punk"));
    EXPECT_EQ(deezerTrackRes->mediaKind, MetadataMediaKind::Music);

    // 6. Apple Music Lookup & MusicQuery Search
    const auto itunesRes = resolveSync(MetadataIdParser::parse(QStringLiteral("itunes:697194953")));
    ASSERT_TRUE(itunesRes.has_value()) << itunesRes.error().toStdString();
    EXPECT_EQ(itunesRes->title, QStringLiteral("Daft Punk - Discovery"));
    EXPECT_EQ(itunesRes->mediaKind, MetadataMediaKind::Music);

    const auto musicQueryRes = resolveSync(MetadataIdParser::parse(QStringLiteral("music:Daft Punk Discovery")));
    ASSERT_TRUE(musicQueryRes.has_value()) << musicQueryRes.error().toStdString();
    EXPECT_EQ(musicQueryRes->title, QStringLiteral("Daft Punk - Discovery"));
    EXPECT_EQ(musicQueryRes->itunesId, QStringLiteral("697194953"));

    // 7. HTTP 500 error propagation
    const auto errRes = resolveSync(MetadataIdParser::parse(QStringLiteral("tvmaze:999999")));
    EXPECT_FALSE(errRes.has_value());
    EXPECT_TRUE(errRes.error().contains(QStringLiteral("500")));

    // 8. Context cancellation guard (destroyed QObject suppresses queued callback)
    bool cancelledCallbackCalled = false;
    {
        auto transientContext = std::make_unique<QObject>();
        resolver.resolve(MetadataIdParser::parse(QStringLiteral("tvmaze:820000")), QString(), QString(),
                         transientContext.get(),
                         [&](std::expected<MetadataInfo, QString>) { cancelledCallbackCalled = true; });
    }
    QCoreApplication::processEvents();
    EXPECT_FALSE(cancelledCallbackCalled);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

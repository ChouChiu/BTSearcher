// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/MetadataIdParser.h"
#include "features/metadata/MetadataResolver.h"
#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"
#include "shared/storage/AppDatabase.h"

#include <QCoreApplication>

#include <gtest/gtest.h>

#include "TestFixtures.h"

using namespace btsearcher;
using btsearcher::test::loadFixtureBytes;

// ============================================================================
// MetadataIdParser Tests
// ============================================================================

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

// ============================================================================
// ReleaseMetadataParser Tests
// ============================================================================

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

    // Book formats
    TorrentResult book;
    book.title = QStringLiteral("Modern C++ Design 2nd Edition [EPUB PDF AZW3]");
    ReleaseMetadataParser::enrich(book);
    EXPECT_TRUE(book.version.contains(QStringLiteral("2nd Edition")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("EPUB")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("PDF")));
    EXPECT_TRUE(book.extraTags.contains(QStringLiteral("AZW3")));

    // Game repack
    TorrentResult game;
    game.title = QStringLiteral("Cyberpunk 2077 v2.12 Build 123456 FitGirl Repack");
    ReleaseMetadataParser::enrich(game);
    EXPECT_TRUE(game.version.contains(QStringLiteral("v2.12")));
    EXPECT_TRUE(game.extraTags.contains(QStringLiteral("FitGirl Repack")));

    // Preserves provider-supplied rating and imdbId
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

    // 2. Square bracket fansub group + bracketed episode
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[悠哈璃羽字幕社][脑洞学生会 / 学生会也有洞][07][1080p][CHS]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("悠哈璃羽字幕社"));
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 7.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP07"));
    }

    // 3. Fansub group + title + bracketed episode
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

    // 5. Batch range with 合集
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("[LoliHouse] 葬送的芙莉莲 / Sousou no Frieren - 01-28 合集 [WebRip 1080p HEVC-10bit AAC]"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("LoliHouse"));
        EXPECT_TRUE(ep.isBatch);
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 1.0);
        EXPECT_DOUBLE_EQ(ep.episodeEnd, 28.0);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("EP01-28"));
    }

    // 6. Western scene TV release (SxxExx + trailing -Group)
    {
        const auto ep = ReleaseMetadataParser::parseReleaseGroupAndEpisode(
            QStringLiteral("Game.of.Thrones.S01E10.2160p.UHD.BluRay.x265-SCOTLUHD"));
        EXPECT_EQ(ep.releaseGroup, QStringLiteral("SCOTLUHD"));
        EXPECT_EQ(ep.seasonNumber, 1);
        EXPECT_DOUBLE_EQ(ep.episodeNumber, 10.0);
        EXPECT_FALSE(ep.isBatch);
        EXPECT_EQ(ep.episodeLabel, QStringLiteral("S01E10"));
    }

    // 7. Fractional episode with v2 revision suffix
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

    // 9. Season batch range, Chinese "第xx话", OVA/SP, and leading tag skip into second bracket group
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

    // 10. enrich() populates fields and preserves already-populated higher-confidence fields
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

// ============================================================================
// MetadataResolver Offline Parsers & Cache Tests
// ============================================================================

TEST(MetadataResolverTest, ParsesAllSevenOfflineApiFixtures) {
    // 1. TMDb movie
    const auto tmdbMovie = MetadataResolver::parseTmdbMovieJson(loadFixtureBytes(QStringLiteral("tmdb_movie.json")));
    ASSERT_TRUE(tmdbMovie.has_value()) << tmdbMovie.error().toStdString();
    EXPECT_EQ(tmdbMovie->idType, MetadataIdType::TmdbMovie);
    EXPECT_EQ(tmdbMovie->tmdbId, QStringLiteral("550"));
    EXPECT_EQ(tmdbMovie->imdbId, QStringLiteral("tt0137523"));
    EXPECT_EQ(tmdbMovie->title, QStringLiteral("Fight Club"));
    EXPECT_EQ(tmdbMovie->year, 1999);
    EXPECT_NEAR(tmdbMovie->rating, 8.438, 1e-3);
    EXPECT_TRUE(tmdbMovie->posterUrl.startsWith(QStringLiteral("https://image.tmdb.org/")));

    // 2. TMDb TV
    const auto tmdbTv = MetadataResolver::parseTmdbTvJson(loadFixtureBytes(QStringLiteral("tmdb_tv.json")));
    ASSERT_TRUE(tmdbTv.has_value()) << tmdbTv.error().toStdString();
    EXPECT_EQ(tmdbTv->idType, MetadataIdType::TmdbTv);
    EXPECT_EQ(tmdbTv->tmdbId, QStringLiteral("1399"));
    EXPECT_EQ(tmdbTv->imdbId, QStringLiteral("tt0944947"));
    EXPECT_EQ(tmdbTv->title, QStringLiteral("Game of Thrones"));
    EXPECT_EQ(tmdbTv->year, 2011);

    // 3. TMDb Find
    const auto tmdbFind = MetadataResolver::parseTmdbFindJson(loadFixtureBytes(QStringLiteral("tmdb_find.json")),
                                                              QStringLiteral("tt1375666"));
    ASSERT_TRUE(tmdbFind.has_value()) << tmdbFind.error().toStdString();
    EXPECT_EQ(tmdbFind->idType, MetadataIdType::Imdb);
    EXPECT_EQ(tmdbFind->imdbId, QStringLiteral("tt1375666"));
    EXPECT_EQ(tmdbFind->tmdbId, QStringLiteral("27205"));
    EXPECT_EQ(tmdbFind->title, QStringLiteral("Inception"));
    EXPECT_EQ(tmdbFind->year, 2010);

    // 4. OMDb
    const auto omdb = MetadataResolver::parseOmdbJson(loadFixtureBytes(QStringLiteral("omdb_movie.json")));
    ASSERT_TRUE(omdb.has_value()) << omdb.error().toStdString();
    EXPECT_EQ(omdb->imdbId, QStringLiteral("tt0133093"));
    EXPECT_EQ(omdb->title, QStringLiteral("The Matrix"));
    EXPECT_EQ(omdb->year, 1999);
    EXPECT_DOUBLE_EQ(omdb->rating, 8.7);
    EXPECT_EQ(omdb->genres.size(), 2);

    // 5. IMDb Suggestion
    const auto imdbSugg = MetadataResolver::parseImdbSuggestionJson(
        loadFixtureBytes(QStringLiteral("imdb_suggestion.json")), QStringLiteral("tt0816692"));
    ASSERT_TRUE(imdbSugg.has_value()) << imdbSugg.error().toStdString();
    EXPECT_EQ(imdbSugg->imdbId, QStringLiteral("tt0816692"));
    EXPECT_EQ(imdbSugg->title, QStringLiteral("Interstellar"));
    EXPECT_EQ(imdbSugg->year, 2014);

    // 6. OpenLibrary ISBN
    const auto book = MetadataResolver::parseOpenLibraryJson(loadFixtureBytes(QStringLiteral("openlibrary_isbn.json")),
                                                             QStringLiteral("9780131103627"));
    ASSERT_TRUE(book.has_value()) << book.error().toStdString();
    EXPECT_EQ(book->idType, MetadataIdType::Isbn);
    EXPECT_EQ(book->isbn, QStringLiteral("9780131103627"));
    EXPECT_EQ(book->title, QStringLiteral("The C Programming Language"));
    EXPECT_EQ(book->year, 1988);
    EXPECT_FALSE(book->posterUrl.isEmpty());

    // 7. Steam AppDetails
    const auto steam = MetadataResolver::parseSteamAppDetailsJson(
        loadFixtureBytes(QStringLiteral("steam_appdetails.json")), QStringLiteral("1245620"));
    ASSERT_TRUE(steam.has_value()) << steam.error().toStdString();
    EXPECT_EQ(steam->idType, MetadataIdType::SteamAppId);
    EXPECT_EQ(steam->steamAppId, QStringLiteral("1245620"));
    EXPECT_EQ(steam->title, QStringLiteral("ELDEN RING"));
    EXPECT_EQ(steam->year, 2022);
    EXPECT_DOUBLE_EQ(steam->rating, 9.4);

    // 8. Bangumi Subject
    const auto bgm = MetadataResolver::parseBangumiSubjectJson(loadFixtureBytes(QStringLiteral("bangumi_subject.json")),
                                                               QStringLiteral("400602"));
    ASSERT_TRUE(bgm.has_value()) << bgm.error().toStdString();
    EXPECT_EQ(bgm->idType, MetadataIdType::Bangumi);
    EXPECT_EQ(bgm->bangumiId, QStringLiteral("400602"));
    EXPECT_EQ(bgm->title, QStringLiteral("葬送的芙莉莲"));
    EXPECT_EQ(bgm->originalTitle, QStringLiteral("葬送のフリーレン"));
    EXPECT_EQ(bgm->year, 2023);
    EXPECT_DOUBLE_EQ(bgm->rating, 8.6);
    EXPECT_EQ(bgm->posterUrl, QStringLiteral("https://lain.bgm.tv/pic/cover/c/13/c5/400602_ZI8Y9.jpg"));

    // 9. AniList GraphQL
    const auto anilistId =
        MetadataIdParser::parse(QStringLiteral("https://anilist.co/anime/154587/Sousou-no-Frieren/"));
    EXPECT_EQ(anilistId.type, MetadataIdType::AniList);
    EXPECT_EQ(anilistId.normalizedId, QStringLiteral("154587"));
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("anilist:manga:105398")).normalizedId, QStringLiteral("105398"));

    const auto anilist = MetadataResolver::parseAniListGraphQlJson(
        loadFixtureBytes(QStringLiteral("anilist_media.json")), QStringLiteral("154587"));
    ASSERT_TRUE(anilist.has_value()) << anilist.error().toStdString();
    EXPECT_EQ(anilist->idType, MetadataIdType::AniList);
    EXPECT_EQ(anilist->anilistId, QStringLiteral("154587"));
    EXPECT_EQ(anilist->title, QStringLiteral("Frieren: Beyond Journey's End"));
    EXPECT_EQ(anilist->year, 2023);
    EXPECT_DOUBLE_EQ(anilist->rating, 9.1);
    EXPECT_TRUE(anilist->searchAliases.contains(QStringLiteral("Sousou no Frieren")));

    // 10. VNDB
    const auto vndbId = MetadataIdParser::parse(QStringLiteral("https://vndb.org/v17"));
    EXPECT_EQ(vndbId.type, MetadataIdType::Vndb);
    EXPECT_EQ(vndbId.normalizedId, QStringLiteral("v17"));
    EXPECT_EQ(MetadataIdParser::parse(QStringLiteral("vndb:17")).normalizedId, QStringLiteral("v17"));

    const auto vndb =
        MetadataResolver::parseVndbJson(loadFixtureBytes(QStringLiteral("vndb_vn.json")), QStringLiteral("v17"));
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

    // Bangumi cache roundtrip preserves bangumiId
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

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

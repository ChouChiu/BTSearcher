// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/MetadataInfo.h"

#include <QByteArray>
#include <QString>

#include <expected>

namespace btsearcher {

class MetadataJsonParsers {
public:
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbMovieJson(const QByteArray& raw,
                                                                                 const QString& fallbackTmdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbTvJson(const QByteArray& raw,
                                                                              const QString& fallbackTmdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbFindJson(const QByteArray& raw,
                                                                                const QString& imdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseOmdbJson(const QByteArray& raw,
                                                                            const QString& fallbackImdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseImdbSuggestionJson(const QByteArray& raw,
                                                                                      const QString& imdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseOpenLibraryJson(const QByteArray& raw,
                                                                                   const QString& isbn = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseSteamAppDetailsJson(const QByteArray& raw,
                                                                                       const QString& appId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseBangumiSubjectJson(const QByteArray& raw,
                                                                                      const QString& fallbackId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseAniListGraphQlJson(const QByteArray& raw,
                                                                                      const QString& fallbackId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseVndbJson(const QByteArray& raw,
                                                                            const QString& fallbackId = {});
};

} // namespace btsearcher

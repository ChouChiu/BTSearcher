// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/metadata/MetadataCache.h"
#include "features/metadata/MetadataIdParser.h"
#include "features/metadata/MetadataJsonParsers.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/net/HttpClient.h"
#include "shared/storage/AppDatabase.h"

#include <QByteArray>
#include <QObject>
#include <QString>

#include <expected>
#include <functional>
#include <memory>
#include <optional>

namespace btsearcher {

class MetadataResolver {
public:
    using ResolveCallback = std::function<void(std::expected<MetadataInfo, QString>)>;

    static constexpr int kCacheTtlDays = MetadataCache::kDefaultTtlDays;

    MetadataResolver(HttpClient& http, AppDatabase& db);
    ~MetadataResolver();

    MetadataResolver(const MetadataResolver&) = delete;
    MetadataResolver& operator=(const MetadataResolver&) = delete;

    void resolve(const ParsedMetadataId& id, const QString& tmdbApiKey, const QString& omdbApiKey, QObject* context,
                 ResolveCallback callback);

    [[nodiscard]] static QString makeCacheKey(const ParsedMetadataId& id);
    [[nodiscard]] std::optional<MetadataInfo> loadFromCache(const QString& key) const;
    bool saveToCache(const QString& key, const MetadataInfo& info);
    bool clearCache();

    // Static JSON parsers forwarded for offline unit tests.
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbMovieJson(const QByteArray& json,
                                                                                 const QString& fallbackTmdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbTvJson(const QByteArray& json,
                                                                              const QString& fallbackTmdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseTmdbFindJson(const QByteArray& json,
                                                                                const QString& imdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseOmdbJson(const QByteArray& json,
                                                                            const QString& fallbackImdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseImdbSuggestionJson(const QByteArray& json,
                                                                                      const QString& imdbId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseOpenLibraryJson(const QByteArray& json,
                                                                                   const QString& isbn = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseSteamAppDetailsJson(const QByteArray& json,
                                                                                       const QString& appId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseBangumiSubjectJson(const QByteArray& json,
                                                                                      const QString& fallbackId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseAniListGraphQlJson(const QByteArray& json,
                                                                                      const QString& fallbackId = {});
    [[nodiscard]] static std::expected<MetadataInfo, QString> parseVndbJson(const QByteArray& json,
                                                                            const QString& fallbackId = {});

private:
    void resolveImdbChain(const QString& cacheKey, const QString& imdbId, const QString& tmdbApiKey,
                          const QString& omdbApiKey, QObject* context, ResolveCallback callback);
    void resolveImdbViaOmdbOrSuggestion(const QString& cacheKey, const QString& imdbId, const QString& omdbApiKey,
                                        QObject* context, ResolveCallback callback);
    void resolveImdbViaSuggestion(const QString& cacheKey, const QString& imdbId, QObject* context,
                                  ResolveCallback callback);

    [[nodiscard]] static RequestOptions buildTmdbRequestOptions(const QString& apiKey);
    [[nodiscard]] static QUrl buildTmdbUrl(const QString& path, const QUrlQuery& extraQuery, const QString& apiKey);

    HttpClient& m_http;
    MetadataCache m_cache;
    std::shared_ptr<bool> m_alive;
};

} // namespace btsearcher

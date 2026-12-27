// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/BangumiMoeProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

Category mapBangumiMoeCategory(const QString& categoryTagId) {
    const QString id = categoryTagId.trimmed().toLower();
    if (id == QLatin1String("549eef6ffe682f7549f1ea8b")) { // Music
        return Category::Music;
    }
    if (id == QLatin1String("549eefebfe682f7549f1ea8c")) { // Comic
        return Category::Books;
    }
    if (id == QLatin1String("549ef015fe682f7549f1ea8d")) { // Game
        return Category::Games;
    }
    if (id == QLatin1String("549ff1db30bcfc225bf9e607")) { // Dorama
        return Category::MoviesTV;
    }
    if (id == QLatin1String("549ef250fe682f7549f1ea91")) { // Other
        return Category::Other;
    }
    return Category::Anime;
}

} // namespace

QString BangumiMoeProvider::id() const {
    return QString::fromLatin1(kId);
}

QString BangumiMoeProvider::displayName() const {
    return QString::fromUtf8(kDisplayName);
}

QString BangumiMoeProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> BangumiMoeProvider::supportedCategories() const {
    return {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games, Category::MoviesTV};
}

bool BangumiMoeProvider::requiresAuth() const {
    return false;
}

QUrl BangumiMoeProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/v2/torrent/search?query=anime"));
}

QUrl BangumiMoeProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/v2/torrent/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), term);
    url.setQuery(q);
    return url;
}

void BangumiMoeProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                                SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const int maxResults = query.maxResultsPerProvider;
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    http.get(url, options, context,
             [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromUtf8(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchJson(response->body, base);
                 if (!parsed) {
                     cb(std::unexpected(parsed.error()));
                     return;
                 }
                 if (maxResults > 0 && parsed->size() > maxResults) {
                     parsed->resize(maxResults);
                 }
                 cb(std::move(*parsed));
             });
}

void BangumiMoeProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                        QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (!callback) {
        return;
    }
    TorrentResult resolved = item;
    if (resolved.magnetUri.isEmpty() && !resolved.infoHash.isEmpty()) {
        resolved.magnetUri = buildMagnetUri(resolved.infoHash, resolved.title);
    }
    callback(std::move(resolved));
}

std::expected<QList<TorrentResult>, QString> BangumiMoeProvider::parseSearchJson(const QByteArray& jsonBytes,
                                                                                 const QString& baseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from Bangumi.moe"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(
            QStringLiteral("Failed to parse Bangumi.moe JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid Bangumi.moe JSON: root is not an object"));
    }

    const auto torrentsIt = root.find("torrents");
    if (torrentsIt == root.end() || !torrentsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(torrentsIt->size()));

    for (const auto& entry : *torrentsIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(entry, "title");
        if (title.isEmpty()) {
            continue;
        }

        const QString torrentId = provider_utils::jsonString(entry, "_id");
        QString infoHash = normalizeInfoHash(provider_utils::jsonString(entry, "infoHash"));
        QString magnet = provider_utils::jsonString(entry, "magnet");
        if (infoHash.isEmpty() && !magnet.isEmpty()) {
            infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnet));
        }
        if (magnet.isEmpty() && !infoHash.isEmpty()) {
            magnet = buildMagnetUri(infoHash, title);
        }

        QString idKey = title;
        if (!torrentId.isEmpty()) {
            idKey = torrentId;
        } else if (!infoHash.isEmpty()) {
            idKey = infoHash;
        }

        TorrentResult item;
        item.id = QStringLiteral("bangumi_moe:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromUtf8(kDisplayName);
        item.title = title;
        item.infoHash = infoHash;
        item.magnetUri = magnet;
        if (!torrentId.isEmpty()) {
            item.detailUrl = base + QStringLiteral("/torrent/") + torrentId;
            item.torrentDownloadUrl = base + QStringLiteral("/download/torrent/%1/%1.torrent").arg(torrentId);
        }

        const auto sizeIt = entry.find("size");
        if (sizeIt != entry.end()) {
            item.sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
        }

        const qint64 seeders = provider_utils::jsonInt64(entry, "seeders", -1);
        const qint64 leechers = provider_utils::jsonInt64(entry, "leechers", -1);
        if (seeders >= 0) {
            item.seeders = static_cast<int>(seeders);
        }
        if (leechers >= 0) {
            item.leechers = static_cast<int>(leechers);
        }

        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(entry, "publish_time"));
        item.category = mapBangumiMoeCategory(provider_utils::jsonString(entry, "category_tag_id"));

        QString teamName;
        if (const auto teamIt = entry.find("team"); teamIt != entry.end() && teamIt->is_object()) {
            teamName = provider_utils::jsonString(*teamIt, "name");
        }
        if (const auto uploaderIt = entry.find("uploader"); uploaderIt != entry.end() && uploaderIt->is_object()) {
            const QString username = provider_utils::jsonString(*uploaderIt, "username");
            if (!username.isEmpty()) {
                item.overview = username;
            }
        }

        ReleaseMetadataParser::enrich(item);
        if (item.releaseGroup.isEmpty() && !teamName.isEmpty()) {
            item.releaseGroup = teamName;
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

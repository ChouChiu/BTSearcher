// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/NekoBtProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {

QString NekoBtProvider::id() const {
    return QString::fromLatin1(kId);
}

QString NekoBtProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString NekoBtProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> NekoBtProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool NekoBtProvider::requiresAuth() const {
    return false;
}

QUrl NekoBtProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/v1/torrents/search?query=frieren&limit=5"));
}

QUrl NekoBtProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = AnimeRssProvider::selectSearchTerm(query, true);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;
    QUrl url(base + QStringLiteral("/api/v1/torrents/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), term);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(q);
    return url;
}

void NekoBtProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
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

void NekoBtProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> NekoBtProvider::parseSearchJson(const QByteArray& jsonBytes,
                                                                             const QString& baseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from NekoBT"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to parse NekoBT JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid NekoBT JSON: root is not an object"));
    }
    if (const auto errIt = root.find("error"); errIt != root.end() && errIt->is_boolean() && errIt->get<bool>()) {
        const QString msg = provider_utils::jsonString(root, "message");
        return std::unexpected(msg.isEmpty() ? QStringLiteral("NekoBT returned an API error") : msg);
    }

    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_object()) {
        return QList<TorrentResult>{};
    }
    const auto resultsIt = dataIt->find("results");
    if (resultsIt == dataIt->end() || !resultsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(resultsIt->size()));

    for (const auto& entry : *resultsIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(entry, "title");
        if (title.isEmpty()) {
            continue;
        }

        const QString torrentId = provider_utils::jsonString(entry, "id");
        QString infoHash = normalizeInfoHash(provider_utils::jsonString(entry, "infohash"));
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
        item.id = QStringLiteral("nekobt:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.infoHash = infoHash;
        item.magnetUri = magnet;
        if (!torrentId.isEmpty()) {
            item.detailUrl = base + QStringLiteral("/torrents/") + torrentId;
            item.torrentDownloadUrl =
                base + QStringLiteral("/api/v1/torrents/") + torrentId + QStringLiteral("/download");
        }

        if (const auto sizeIt = entry.find("filesize"); sizeIt != entry.end()) {
            item.sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
        }
        if (const qint64 seeders = provider_utils::jsonInt64(entry, "seeders", -1); seeders >= 0) {
            item.seeders = static_cast<int>(seeders);
        }
        if (const qint64 leechers = provider_utils::jsonInt64(entry, "leechers", -1); leechers >= 0) {
            item.leechers = static_cast<int>(leechers);
        }

        const qint64 uploadedMs = provider_utils::jsonInt64(entry, "uploaded_at", -1);
        if (uploadedMs > 0) {
            item.uploadTime = QDateTime::fromMSecsSinceEpoch(uploadedMs, QTimeZone::UTC);
        }

        item.category = Category::Anime;

        if (const auto batchIt = entry.find("batch");
            batchIt != entry.end() && batchIt->is_boolean() && batchIt->get<bool>()) {
            provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Batch"));
        }
        if (const auto otlIt = entry.find("otl"); otlIt != entry.end() && otlIt->is_boolean() && otlIt->get<bool>()) {
            provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Official"));
        }

        QString groupName;
        if (const auto groupsIt = entry.find("groups");
            groupsIt != entry.end() && groupsIt->is_array() && !groupsIt->empty()) {
            const auto& firstGroup = groupsIt->at(0);
            if (firstGroup.is_object()) {
                groupName = provider_utils::jsonString(firstGroup, "display_name");
                if (groupName.isEmpty()) {
                    groupName = provider_utils::jsonString(firstGroup, "name");
                }
            }
        }
        if (const auto uploaderIt = entry.find("uploader"); uploaderIt != entry.end() && uploaderIt->is_object()) {
            const QString uploaderName = provider_utils::jsonString(*uploaderIt, "display_name");
            if (!uploaderName.isEmpty()) {
                item.overview = uploaderName;
            }
        }

        ReleaseMetadataParser::enrich(item);
        if (item.releaseGroup.isEmpty() && !groupName.isEmpty()) {
            item.releaseGroup = groupName;
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

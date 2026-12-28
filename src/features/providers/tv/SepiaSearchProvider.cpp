// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/SepiaSearchProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {

QString SepiaSearchProvider::id() const {
    return QString::fromLatin1(kId);
}

QString SepiaSearchProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString SepiaSearchProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> SepiaSearchProvider::supportedCategories() const {
    return {Category::Movies, Category::TV, Category::Music, Category::Anime, Category::Games};
}

QUrl SepiaSearchProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/v1/search/videos?search=blender&count=3&nsfw=false"));
}

QUrl SepiaSearchProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const int count = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;
    QUrl url(base + QStringLiteral("/api/v1/search/videos"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("search"), term);
    q.addQueryItem(QStringLiteral("count"), QString::number(count));
    q.addQueryItem(QStringLiteral("nsfw"), QStringLiteral("false"));
    url.setQuery(q);
    return url;
}

QUrl SepiaSearchProvider::buildVideoApiUrl(const QString& watchUrl) {
    const QUrl parsed(watchUrl.trimmed());
    if (!parsed.isValid() || parsed.scheme().isEmpty() || parsed.host().isEmpty()) {
        return {};
    }
    static const RE2 kVideoIdRe(R"(/(?:videos/watch|w)/([A-Za-z0-9-]+))");
    std::string cap;
    if (!RE2::PartialMatch(parsed.path().toStdString(), kVideoIdRe, &cap)) {
        return {};
    }
    QString origin = QStringLiteral("%1://%2").arg(parsed.scheme(), parsed.host());
    if (parsed.port() > 0) {
        origin += QStringLiteral(":%1").arg(parsed.port());
    }
    return QUrl(origin + QStringLiteral("/api/v1/videos/") + QString::fromStdString(cap));
}

void SepiaSearchProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
             [maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchJson(response->body);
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

void SepiaSearchProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                         QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    const QUrl apiUrl = buildVideoApiUrl(item.detailUrl);
    if (!apiUrl.isValid() || apiUrl.isEmpty()) {
        callback(item);
        return;
    }

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    http.get(apiUrl, options, context,
             [item, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response || !response->isSuccess()) {
                     cb(item);
                     return;
                 }
                 auto resolved = parseVideoDetailJson(item, response->body);
                 if (resolved) {
                     cb(std::move(*resolved));
                 } else {
                     cb(item);
                 }
             });
}

std::expected<QList<TorrentResult>, QString> SepiaSearchProvider::parseSearchJson(const QByteArray& jsonBytes) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty JSON response from PeerTube Sepia Search"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse PeerTube JSON: %1")
                                   .arg(QString::fromUtf8(ex.what())));
    }

    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_array()) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(dataIt->size()));

    for (const auto& entry : *dataIt) {
        if (!entry.is_object()) {
            continue;
        }
        if (const auto nsfwIt = entry.find("nsfw");
            nsfwIt != entry.end() && nsfwIt->is_boolean() && nsfwIt->get<bool>()) {
            continue;
        }

        const QString title = provider_utils::jsonString(entry, "name");
        const QString watchUrl = provider_utils::jsonString(entry, "url");
        const QString uuid = provider_utils::jsonString(entry, "uuid");
        if (title.isEmpty() || watchUrl.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("peertube:") + (!uuid.isEmpty() ? uuid : watchUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = watchUrl;
        item.posterUrl = provider_utils::jsonString(entry, "thumbnailUrl");
        item.category = Category::Movies;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(entry, "publishedAt"));

        QString overview = provider_utils::jsonString(entry, "truncatedDescription");
        if (overview.isEmpty()) {
            overview = provider_utils::jsonString(entry, "description");
        }
        item.overview = overview;

        if (const auto chanIt = entry.find("channel"); chanIt != entry.end() && chanIt->is_object()) {
            const QString channelName = provider_utils::jsonString(*chanIt, "displayName");
            if (!channelName.isEmpty()) {
                item.releaseGroup = channelName;
            }
        }

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("PeerTube"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("WebTorrent"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString> SepiaSearchProvider::parseVideoDetailJson(const TorrentResult& baseItem,
                                                                                const QByteArray& jsonBytes) {
    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception&) {
        return baseItem;
    }
    if (!root.is_object()) {
        return baseItem;
    }

    const nlohmann::json* filesArr = nullptr;
    if (const auto fIt = root.find("files"); fIt != root.end() && fIt->is_array() && !fIt->empty()) {
        filesArr = &(*fIt);
    } else if (const auto spIt = root.find("streamingPlaylists");
               spIt != root.end() && spIt->is_array() && !spIt->empty() && spIt->at(0).is_object()) {
        const auto& firstSp = spIt->at(0);
        if (const auto spfIt = firstSp.find("files"); spfIt != firstSp.end() && spfIt->is_array() && !spfIt->empty()) {
            filesArr = &(*spfIt);
        }
    }

    if (filesArr == nullptr) {
        return baseItem;
    }

    const nlohmann::json* bestFile = nullptr;
    qint64 bestResId = -1;
    for (const auto& f : *filesArr) {
        if (!f.is_object()) {
            continue;
        }
        qint64 resId = 0;
        if (const auto rIt = f.find("resolution"); rIt != f.end() && rIt->is_object()) {
            resId = provider_utils::jsonInt64(*rIt, "id", 0);
        }
        if (bestFile == nullptr || resId > bestResId) {
            bestResId = resId;
            bestFile = &f;
        }
    }

    if (bestFile == nullptr) {
        return baseItem;
    }

    TorrentResult updated = baseItem;
    const QString magnet = provider_utils::jsonString(*bestFile, "magnetUri");
    const QString torrentUrl = provider_utils::jsonString(*bestFile, "torrentUrl");
    const QString directUrl = provider_utils::jsonString(*bestFile, "fileDownloadUrl");
    const qint64 sizeBytes = provider_utils::jsonInt64(*bestFile, "size", -1);

    if (!magnet.isEmpty()) {
        updated.magnetUri = magnet;
        updated.infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnet));
    }
    if (!torrentUrl.isEmpty()) {
        updated.torrentDownloadUrl = torrentUrl;
        updated.isDirectDownload = false;
    } else if (!directUrl.isEmpty()) {
        updated.torrentDownloadUrl = directUrl;
        updated.isDirectDownload = true;
    }
    if (sizeBytes > 0) {
        updated.sizeBytes = sizeBytes;
    }

    ReleaseMetadataParser::enrich(updated);
    return updated;
}

} // namespace btsearcher

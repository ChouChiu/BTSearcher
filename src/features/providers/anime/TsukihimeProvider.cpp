// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/TsukihimeProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

bool hasAsciiAlnum(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
            (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            ++count;
        }
    }
    return count >= 2;
}

} // namespace

QString TsukihimeProvider::id() const {
    return QString::fromLatin1(kId);
}

QString TsukihimeProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString TsukihimeProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> TsukihimeProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool TsukihimeProvider::requiresAuth() const {
    return false;
}

QString TsukihimeProvider::resolveApiBaseUrl(const QString& baseUrl) {
    QString norm = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QUrl parsed(norm);
    const QString host = parsed.host().toLower();
    if (host == QLatin1String("tsukihime.org") || host == QLatin1String("www.tsukihime.org")) {
        return QString::fromLatin1(kDefaultApiBaseUrl);
    }
    return norm;
}

QString TsukihimeProvider::resolveWebBaseUrl(const QString& baseUrl) {
    QString norm = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QUrl parsed(norm);
    if (parsed.host().toLower() == QLatin1String("api.tsukihime.org")) {
        return QString::fromLatin1(kDefaultBaseUrl);
    }
    return norm;
}

QUrl TsukihimeProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString apiBase = resolveApiBaseUrl(config.effectiveBaseUrl());
    return QUrl(apiBase + QStringLiteral("/v1/search/torrents?q=frieren&limit=5"));
}

QString TsukihimeProvider::selectSearchTerm(const SearchQuery& query) {
    QString primary = query.queryText().trimmed();
    if (hasAsciiAlnum(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            if (hasAsciiAlnum(trimmed)) {
                return trimmed;
            }
        }
        QString orig = query.metadata->originalTitle.trimmed();
        if (orig.size() >= 2) {
            return orig;
        }
    }
    if (primary.size() >= 2) {
        return primary;
    }
    return {};
}

QUrl TsukihimeProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.size() < 2) {
        return {};
    }
    const QString apiBase = resolveApiBaseUrl(baseUrl);
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 100) : 50;
    QUrl url(apiBase + QStringLiteral("/v1/search/torrents"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(q);
    return url;
}

void TsukihimeProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString effectiveBase = config.effectiveBaseUrl();
    const QUrl url = buildSearchUrl(query, effectiveBase);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString webBase = resolveWebBaseUrl(effectiveBase);
    const int maxResults = query.maxResultsPerProvider;
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    http.get(url, options, context,
             [webBase, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchJson(response->body, webBase);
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

void TsukihimeProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> TsukihimeProvider::parseSearchJson(const QByteArray& jsonBytes,
                                                                                const QString& webBaseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from Tsukihime"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to parse Tsukihime JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid Tsukihime JSON: root is not an object"));
    }
    if (const auto errIt = root.find("error"); errIt != root.end() && errIt->is_boolean() && errIt->get<bool>()) {
        return std::unexpected(QStringLiteral("Tsukihime API returned an error"));
    }

    const auto resultsIt = root.find("results");
    if (resultsIt == root.end() || !resultsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString webBase = resolveWebBaseUrl(webBaseUrl);
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(resultsIt->size()));

    for (const auto& entry : *resultsIt) {
        if (!entry.is_object()) {
            continue;
        }
        if (provider_utils::jsonInt64(entry, "is_adult", 0) != 0) {
            continue;
        }

        const QString title = provider_utils::jsonString(entry, "name");
        if (title.isEmpty()) {
            continue;
        }

        const QString torrentId = provider_utils::jsonString(entry, "id");
        const QString infoHash = normalizeInfoHash(provider_utils::jsonString(entry, "btih"));

        QString idKey = title;
        if (!torrentId.isEmpty()) {
            idKey = torrentId;
        } else if (!infoHash.isEmpty()) {
            idKey = infoHash;
        }

        TorrentResult item;
        item.id = QStringLiteral("tsukihime:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            item.magnetUri = buildMagnetUri(infoHash, title);
        }
        if (!torrentId.isEmpty()) {
            item.detailUrl = webBase + QStringLiteral("/view/") + torrentId;
        }

        const qint64 nyaaId = provider_utils::jsonInt64(entry, "nyaa_id", 0);
        const qint64 nekobtId = provider_utils::jsonInt64(entry, "nekobt_id", 0);
        if (nyaaId > 0) {
            item.torrentDownloadUrl = QStringLiteral("https://nyaa.si/download/%1.torrent").arg(nyaaId);
        } else if (nekobtId > 0) {
            item.torrentDownloadUrl = QStringLiteral("https://nekobt.to/api/v1/torrents/%1/download").arg(nekobtId);
        }

        if (const auto sizeIt = entry.find("totalsize"); sizeIt != entry.end()) {
            item.sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
        }

        qint64 timestampSec = provider_utils::jsonInt64(entry, "source_date", -1);
        if (timestampSec <= 0) {
            timestampSec = provider_utils::jsonInt64(entry, "added_date", -1);
        }
        if (timestampSec > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(timestampSec, QTimeZone::UTC);
        }

        item.category = Category::Anime;

        if (const auto animeIt = entry.find("anime"); animeIt != entry.end() && animeIt->is_object()) {
            const QString thumb = provider_utils::jsonString(*animeIt, "thumbnail");
            if (!thumb.isEmpty()) {
                item.posterUrl = thumb;
            }
            const QString animeTitle = provider_utils::jsonString(*animeIt, "title");
            if (!animeTitle.isEmpty()) {
                item.overview = animeTitle;
            }
        }

        QString groupName;
        if (const auto groupIt = entry.find("group"); groupIt != entry.end() && groupIt->is_object()) {
            groupName = provider_utils::jsonString(*groupIt, "name");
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

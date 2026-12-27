// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/ByrutGameProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QMutexLocker>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString extractDownloadUrl(const HtmlDocument& doc, const QString& base) {
    const auto topLinks = doc.findByClass(QStringLiteral("itemtop_games"));
    for (const HtmlNode& node : topLinks) {
        if (node.tag() == QLatin1String("a")) {
            const QString href = node.attr(QStringLiteral("href")).trimmed();
            if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive)) {
                return provider_utils::resolveUrl(base, href);
            }
        }
    }

    const auto downLinks = doc.findByClass(QStringLiteral("itemdown_games"));
    for (const HtmlNode& node : downLinks) {
        if (node.tag() == QLatin1String("a")) {
            const QString href = node.attr(QStringLiteral("href")).trimmed();
            if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive)) {
                return provider_utils::resolveUrl(base, href);
            }
        }
    }

    const auto allLinks = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : allLinks) {
        const QString href = link.attr(QStringLiteral("href")).trimmed();
        if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive) &&
            !href.contains(QLatin1String("magnet=1"), Qt::CaseInsensitive)) {
            return provider_utils::resolveUrl(base, href);
        }
    }

    return {};
}

qint64 extractDetailSizeBytes(const HtmlDocument& doc) {
    const HtmlNode itemdownSize = doc.findFirstByClass(QStringLiteral("itemdown_size"));
    if (itemdownSize.isValid()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(itemdownSize.trimmedText());
        if (bytes > 0) {
            return bytes;
        }
    }

    const auto links = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : links) {
        const QString dataSize = link.attr(QStringLiteral("data-size")).trimmed();
        if (!dataSize.isEmpty()) {
            const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(dataSize);
            if (bytes > 0) {
                return bytes;
            }
        }
    }

    const HtmlNode distSize = doc.findFirstByClass(QStringLiteral("dist_size"));
    if (distSize.isValid()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(distSize.trimmedText());
        if (bytes > 0) {
            return bytes;
        }
    }

    return -1;
}

double extractSteamRating(const HtmlDocument& doc) {
    const HtmlNode ratingBox = doc.findFirstByClass(QStringLiteral("box-steamrating"));
    if (!ratingBox.isValid()) {
        return -1.0;
    }

    static const RE2 kPercentRe(R"((\d{1,3}(?:\.\d+)?)\s*%)");

    const HtmlNode scoreNode = ratingBox.findFirstByClass(QStringLiteral("steam-reviews__score"));
    if (scoreNode.isValid()) {
        std::string cap;
        if (RE2::PartialMatch(scoreNode.trimmedText().toStdString(), kPercentRe, &cap)) {
            bool ok = false;
            const double pct = QString::fromStdString(cap).toDouble(&ok);
            if (ok && pct >= 0.0 && pct <= 100.0) {
                return std::clamp(pct / 10.0, 0.0, 10.0);
            }
        }
    }

    {
        std::string cap;
        if (RE2::PartialMatch(ratingBox.trimmedText().toStdString(), kPercentRe, &cap)) {
            bool ok = false;
            const double pct = QString::fromStdString(cap).toDouble(&ok);
            if (ok && pct >= 0.0 && pct <= 100.0) {
                return std::clamp(pct / 10.0, 0.0, 10.0);
            }
        }
    }

    const HtmlNode historyScript = ratingBox.findById(QStringLiteral("steam-history-data"));
    if (historyScript.isValid()) {
        static const RE2 kOverallRe(R"("overall"\s*:\s*(\d{1,3}))");
        std::string cap;
        if (RE2::PartialMatch(historyScript.innerText().toStdString(), kOverallRe, &cap)) {
            bool ok = false;
            const double pct = QString::fromStdString(cap).toDouble(&ok);
            if (ok && pct >= 0.0 && pct <= 100.0) {
                return std::clamp(pct / 10.0, 0.0, 10.0);
            }
        }
    }

    return -1.0;
}

} // namespace

ByrutGameProvider::ByrutGameProvider() : m_detailCache(std::make_shared<DetailCache>()) {}

QString ByrutGameProvider::id() const {
    return QStringLiteral("byrutgame");
}

QString ByrutGameProvider::displayName() const {
    return QStringLiteral("ByrutGame");
}

QString ByrutGameProvider::defaultBaseUrl() const {
    return QStringLiteral("https://byrutgame.org");
}

QList<Category> ByrutGameProvider::supportedCategories() const {
    return {Category::Games};
}

QUrl ByrutGameProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    QUrl url(base + QStringLiteral("/engine/ajax/controller.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("mod"), QStringLiteral("game_search"));
    urlQuery.addQueryItem(QStringLiteral("action"), QStringLiteral("suggest"));
    urlQuery.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> ByrutGameProvider::parseSuggestJson(const QByteArray& rawJson,
                                                                                 const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty response from ByrutGame"));
    }

    const json doc = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse ByrutGame JSON"));
    }
    if (!doc.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected JSON payload from ByrutGame"));
    }

    const auto itemsIt = doc.find("items");
    if (itemsIt == doc.end() || !itemsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(itemsIt->size()));

    for (const json& obj : *itemsIt) {
        if (!obj.is_object()) {
            continue;
        }
        if (jsonBool(obj, "no_torrent", false)) {
            continue;
        }

        const QString rawId = jsonString(obj, "id").trimmed();
        const QString title = jsonString(obj, "title").trimmed();
        const QString detailUrl = provider_utils::resolveUrl(base, jsonString(obj, "url"));
        if (title.isEmpty() || detailUrl.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("byrutgame:") + (!rawId.isEmpty() ? rawId : detailUrl);
        item.providerId = QStringLiteral("byrutgame");
        item.providerName = QStringLiteral("ByrutGame");
        item.title = title;
        item.detailUrl = detailUrl;
        item.posterUrl = provider_utils::resolveUrl(base, jsonString(obj, "poster"));
        item.category = Category::Games;

        const QString year = jsonString(obj, "year").trimmed();
        if (!year.isEmpty()) {
            appendUniqueCaseInsensitive(item.extraTags, year);
        }

        const QString ruStatus = jsonString(obj, "ru").trimmed().toLower();
        if (ruStatus == QLatin1String("text")) {
            appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("RU Text"));
        } else if (ruStatus == QLatin1String("voice")) {
            appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("RU Voice"));
        } else if (!ruStatus.isEmpty() && ruStatus != QLatin1String("false") && ruStatus != QLatin1String("0")) {
            appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("RU: ") + ruStatus);
        }

        if (jsonBool(obj, "lan", false)) {
            appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("LAN/Co-op"));
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

TorrentResult ByrutGameProvider::parseDetailHtml(const QByteArray& html, const TorrentResult& baseItem,
                                                 const QString& baseUrl) {
    TorrentResult updated = baseItem;
    if (html.trimmed().isEmpty()) {
        return updated;
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    const QString downloadUrl = extractDownloadUrl(doc, base);
    if (!downloadUrl.isEmpty()) {
        updated.torrentDownloadUrl = downloadUrl;
    }

    const HtmlNode versionNode = doc.findFirstByClass(QStringLiteral("subhnamever"));
    if (versionNode.isValid()) {
        const QString versionText = versionNode.trimmedText().simplified();
        if (!versionText.isEmpty()) {
            updated.version = versionText;
            updated.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(versionText);
        }
    }

    const qint64 sizeBytes = extractDetailSizeBytes(doc);
    if (sizeBytes > 0) {
        updated.sizeBytes = sizeBytes;
    }

    const double rating = extractSteamRating(doc);
    if (rating >= 0.0) {
        updated.rating = rating;
    }

    if (updated.magnetUri.isEmpty()) {
        const auto links = doc.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                updated.magnetUri = href;
                if (updated.infoHash.isEmpty()) {
                    updated.infoHash = extractInfoHashFromMagnet(href);
                }
                break;
            }
        }
    }

    const QString preservedVersion = updated.version;
    const QString preservedVersionKey = updated.versionSortKey;
    const double preservedRating = updated.rating;

    ReleaseMetadataParser::enrich(updated);

    if (!preservedVersion.isEmpty()) {
        updated.version = preservedVersion;
        updated.versionSortKey = preservedVersionKey;
    }
    if (preservedRating >= 0.0) {
        updated.rating = preservedRating;
    }

    return updated;
}

void ByrutGameProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::Games) {
        callback(QList<TorrentResult>{});
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, options, context,
             [base, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, resp)));
                     return;
                 }

                 auto parsed = parseSuggestJson(resp.body, base);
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

void ByrutGameProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                       QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }

    const QString detailUrl = item.detailUrl.trimmed();
    if (detailUrl.isEmpty()) {
        callback(
            std::unexpected(QCoreApplication::translate("btsearcher::Providers", "ByrutGame detail URL is empty")));
        return;
    }

    if (!item.torrentDownloadUrl.trimmed().isEmpty() && item.sizeBytes > 0) {
        callback(item);
        return;
    }

    {
        QMutexLocker lock(&m_detailCache->mutex);
        const auto it = m_detailCache->byDetailUrl.constFind(detailUrl);
        if (it != m_detailCache->byDetailUrl.cend()) {
            TorrentResult merged = item;
            const TorrentResult& cached = it.value();
            if (merged.torrentDownloadUrl.isEmpty()) {
                merged.torrentDownloadUrl = cached.torrentDownloadUrl;
            }
            if (merged.magnetUri.isEmpty()) {
                merged.magnetUri = cached.magnetUri;
            }
            if (merged.infoHash.isEmpty()) {
                merged.infoHash = cached.infoHash;
            }
            if (!cached.version.isEmpty()) {
                merged.version = cached.version;
                merged.versionSortKey = cached.versionSortKey;
            }
            if (cached.sizeBytes > 0) {
                merged.sizeBytes = cached.sizeBytes;
            }
            if (cached.rating >= 0.0) {
                merged.rating = cached.rating;
            }
            callback(std::move(merged));
            return;
        }
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    const QString providerDisplayName = displayName();
    auto cache = m_detailCache;

    http.get(QUrl(detailUrl), options, context,
             [item, detailUrl, base, providerDisplayName, cache = std::move(cache),
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, resp)));
                     return;
                 }

                 TorrentResult updated = parseDetailHtml(resp.body, item, base);
                 {
                     QMutexLocker lock(&cache->mutex);
                     cache->byDetailUrl.insert(detailUrl, updated);
                 }
                 cb(std::move(updated));
             });
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/ZenodoProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {

QString ZenodoProvider::id() const {
    return QString::fromLatin1(kId);
}

QString ZenodoProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString ZenodoProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> ZenodoProvider::supportedCategories() const {
    return {Category::Datasets, Category::Books, Category::Software};
}

QUrl ZenodoProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/records?q=dataset&size=1"));
}

QUrl ZenodoProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/records"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 25) : 25;
    uq.addQueryItem(QStringLiteral("size"), QString::number(limit));
    if (query.category == Category::Datasets) {
        uq.addQueryItem(QStringLiteral("type"), QStringLiteral("dataset"));
    } else if (query.category == Category::Software) {
        uq.addQueryItem(QStringLiteral("type"), QStringLiteral("software"));
    } else if (query.category == Category::Books) {
        uq.addQueryItem(QStringLiteral("type"), QStringLiteral("publication"));
    }
    url.setQuery(uq);
    return url;
}

void ZenodoProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
    if (!callback) {
        return;
    }
    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = provider_utils::buildRequestOptions(config);

    http.get(url, options, context, [cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
        if (!response) {
            cb(std::unexpected(response.error()));
            return;
        }
        if (!response->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
            return;
        }
        cb(parseSearchJson(response->body));
    });
}

std::expected<QList<TorrentResult>, QString> ZenodoProvider::parseSearchJson(const QByteArray& body) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from Zenodo"));
    }

    const auto hitsObj = root.find("hits");
    if (hitsObj == root.end() || !hitsObj->is_object()) {
        return QList<TorrentResult>{};
    }
    const auto hitsArr = hitsObj->find("hits");
    if (hitsArr == hitsObj->end() || !hitsArr->is_array()) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    for (const auto& rec : *hitsArr) {
        if (!rec.is_object()) {
            continue;
        }
        const qint64 recId = provider_utils::jsonInt64(rec, "id", -1);
        const auto metaIt = rec.find("metadata");
        if (recId < 0 || metaIt == rec.end() || !metaIt->is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(*metaIt, "title");
        if (title.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("zenodo:%1").arg(recId);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        if (const auto linksIt = rec.find("links"); linksIt != rec.end() && linksIt->is_object()) {
            item.detailUrl = provider_utils::jsonString(*linksIt, "self_html");
            if (item.detailUrl.isEmpty()) {
                item.detailUrl = provider_utils::jsonString(*linksIt, "html");
            }
        }
        if (item.detailUrl.isEmpty()) {
            item.detailUrl = QStringLiteral("https://zenodo.org/records/%1").arg(recId);
        }

        qint64 totalBytes = 0;
        if (const auto filesIt = rec.find("files"); filesIt != rec.end() && filesIt->is_array()) {
            for (const auto& f : *filesIt) {
                if (!f.is_object()) {
                    continue;
                }
                const qint64 sz = provider_utils::jsonInt64(f, "size", 0);
                if (sz > 0) {
                    totalBytes += sz;
                }
                if (item.torrentDownloadUrl.isEmpty()) {
                    if (const auto fLinks = f.find("links"); fLinks != f.end() && fLinks->is_object()) {
                        item.torrentDownloadUrl = provider_utils::jsonString(*fLinks, "self");
                    }
                }
            }
        }
        if (totalBytes > 0) {
            item.sizeBytes = totalBytes;
        }

        item.category = Category::Datasets;
        if (const auto resType = metaIt->find("resource_type"); resType != metaIt->end() && resType->is_object()) {
            const QString typeStr = provider_utils::jsonString(*resType, "type").toLower();
            if (typeStr == QLatin1String("software")) {
                item.category = Category::Software;
            } else if (typeStr == QLatin1String("publication")) {
                item.category = Category::Books;
            }
            if (const QString label = provider_utils::jsonString(*resType, "title"); !label.isEmpty()) {
                provider_utils::appendUniqueTag(item.extraTags, label);
            }
        }

        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(rec, "created"));
        item.overview =
            provider_utils::htmlFragmentToPlainText(provider_utils::jsonString(*metaIt, "description")).left(400);
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Open Science"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

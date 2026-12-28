// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/HuggingFaceDatasetsProvider.h"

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

QString HuggingFaceDatasetsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString HuggingFaceDatasetsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString HuggingFaceDatasetsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> HuggingFaceDatasetsProvider::supportedCategories() const {
    return {Category::Datasets};
}

QUrl HuggingFaceDatasetsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/datasets?search=mnist&limit=1"));
}

QUrl HuggingFaceDatasetsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/datasets"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("search"), query.queryText().trimmed());
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;
    uq.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(uq);
    return url;
}

void HuggingFaceDatasetsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                         QObject* context, SearchCallback callback) {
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

    http.get(url, options, context,
             [base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 cb(parseSearchJson(response->body, base));
             });
}

std::expected<QList<TorrentResult>, QString> HuggingFaceDatasetsProvider::parseSearchJson(const QByteArray& body,
                                                                                          const QString& baseUrl) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_array()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from Hugging Face Datasets"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const auto& entry : root) {
        if (!entry.is_object()) {
            continue;
        }
        const QString repoId = provider_utils::jsonString(entry, "id");
        if (repoId.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("hf_dataset:") + repoId;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = repoId;
        item.detailUrl = base + QStringLiteral("/datasets/") + repoId;
        item.category = Category::Datasets;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(entry, "lastModified"));
        item.overview = provider_utils::jsonString(entry, "description").left(400);
        if (const qint64 downloads = provider_utils::jsonInt64(entry, "downloads", -1); downloads >= 0) {
            provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("%1 downloads").arg(downloads));
        }
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Dataset"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

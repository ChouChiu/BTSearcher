// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/WikisourceProvider.h"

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

QString WikisourceProvider::id() const {
    return QString::fromLatin1(kId);
}

QString WikisourceProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString WikisourceProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> WikisourceProvider::supportedCategories() const {
    return {Category::Books};
}

QUrl WikisourceProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/w/api.php?action=query&list=search&srsearch=test&format=json&srlimit=1"));
}

QUrl WikisourceProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/w/api.php"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("action"), QStringLiteral("query"));
    uq.addQueryItem(QStringLiteral("list"), QStringLiteral("search"));
    uq.addQueryItem(QStringLiteral("srsearch"), query.queryText().trimmed());
    uq.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;
    uq.addQueryItem(QStringLiteral("srlimit"), QString::number(limit));
    url.setQuery(uq);
    return url;
}

void WikisourceProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("User-Agent", "BTSearcher/1.0 (+https://github.com/chouchiu/BTSearcher)");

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

std::expected<QList<TorrentResult>, QString> WikisourceProvider::parseSearchJson(const QByteArray& body,
                                                                                 const QString& baseUrl) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from Wikisource"));
    }

    const auto queryIt = root.find("query");
    if (queryIt == root.end() || !queryIt->is_object()) {
        return QList<TorrentResult>{};
    }
    const auto searchIt = queryIt->find("search");
    if (searchIt == queryIt->end() || !searchIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const auto& entry : *searchIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(entry, "title");
        const qint64 pageId = provider_utils::jsonInt64(entry, "pageid", -1);
        if (title.isEmpty() || pageId < 0) {
            continue;
        }

        const QString encodedTitle = QString::fromLatin1(QUrl::toPercentEncoding(title));
        TorrentResult item;
        item.id = QStringLiteral("wikisource_zh:%1").arg(pageId);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = base + QStringLiteral("/wiki/") + encodedTitle;
        item.torrentDownloadUrl =
            QStringLiteral("https://ws-export.wmcloud.org/?lang=zh&format=epub&page=") + encodedTitle;
        item.sizeBytes = provider_utils::jsonInt64(entry, "size", -1);
        item.category = Category::Books;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(entry, "timestamp"));
        item.overview = provider_utils::htmlFragmentToPlainText(provider_utils::jsonString(entry, "snippet")).left(300);
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("EPUB"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Public Domain"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

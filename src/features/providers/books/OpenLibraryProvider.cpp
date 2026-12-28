// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/OpenLibraryProvider.h"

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

QString OpenLibraryProvider::id() const {
    return QString::fromLatin1(kId);
}

QString OpenLibraryProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString OpenLibraryProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> OpenLibraryProvider::supportedCategories() const {
    return {Category::Books};
}

QUrl OpenLibraryProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search.json?q=science&limit=1"));
}

QUrl OpenLibraryProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/search.json"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;
    uq.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(uq);
    return url;
}

void OpenLibraryProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

std::expected<QList<TorrentResult>, QString> OpenLibraryProvider::parseSearchJson(const QByteArray& body,
                                                                                  const QString& baseUrl) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from Open Library"));
    }

    const auto docsIt = root.find("docs");
    if (docsIt == root.end() || !docsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const auto& doc : *docsIt) {
        if (!doc.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(doc, "title");
        const QString key = provider_utils::jsonString(doc, "key");
        if (title.isEmpty() || key.isEmpty()) {
            continue;
        }

        QString author;
        if (const auto authIt = doc.find("author_name");
            authIt != doc.end() && authIt->is_array() && !authIt->empty()) {
            author = jsonString((*authIt)[0]).trimmed();
        }
        const int year = jsonInt(doc, "first_publish_year", 0);

        TorrentResult item;
        item.id = QStringLiteral("openlibrary:") + key;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = author.isEmpty() ? title : QStringLiteral("%1 - %2").arg(title, author);
        if (year > 0) {
            item.title += QStringLiteral(" (%1)").arg(year);
        }
        item.detailUrl = provider_utils::resolveUrl(base, key);
        item.category = Category::Books;

        if (const auto iaIt = doc.find("ia"); iaIt != doc.end() && iaIt->is_array() && !iaIt->empty()) {
            const QString iaId = jsonString((*iaIt)[0]).trimmed();
            if (!iaId.isEmpty()) {
                item.torrentDownloadUrl =
                    QStringLiteral("https://archive.org/download/%1/%1_archive.torrent").arg(iaId);
                provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Archive Torrent"));
            }
        }
        if (const int coverId = jsonInt(doc, "cover_i", 0); coverId > 0) {
            item.posterUrl = QStringLiteral("https://covers.openlibrary.org/b/id/%1-M.jpg").arg(coverId);
        }
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Open Library"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

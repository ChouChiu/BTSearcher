// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/ArxivProvider.h"

#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <pugixml.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {

QString ArxivProvider::id() const {
    return QString::fromLatin1(kId);
}

QString ArxivProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString ArxivProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> ArxivProvider::supportedCategories() const {
    return {Category::All, Category::Books};
}

bool ArxivProvider::requiresAuth() const {
    return false;
}

QUrl ArxivProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/query?search_query=all:transformer&max_results=1"));
}

QUrl ArxivProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/query"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("search_query"), QStringLiteral("all:") + term);
    q.addQueryItem(QStringLiteral("max_results"), QString::number(std::clamp(query.maxResultsPerProvider, 1, 30)));
    url.setQuery(q);
    return url;
}

void ArxivProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                           SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QUrl url = buildSearchUrl(query, config.effectiveBaseUrl());
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config);
    http.get(url, options, context, [cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
        if (!res.has_value()) {
            cb(std::unexpected(QStringLiteral("arXiv request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseAtomXml(res->body));
    });
}

void ArxivProvider::resolveDetails(const TorrentResult& item, const SiteConfig&, HttpClient&, QObject*,
                                   DetailCallback callback) {
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> ArxivProvider::parseAtomXml(const QByteArray& xml) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from arXiv"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parsed = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parsed) {
        return std::unexpected(
            QStringLiteral("Failed to parse arXiv XML: %1").arg(QString::fromUtf8(parsed.description())));
    }

    const pugi::xml_node feed = doc.child("feed");
    if (!feed) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    for (const pugi::xml_node entry : feed.children("entry")) {
        const QString rawTitle = QString::fromUtf8(entry.child_value("title")).simplified();
        const QString entryId = QString::fromUtf8(entry.child_value("id")).trimmed();
        if (rawTitle.isEmpty() || entryId.isEmpty()) {
            continue;
        }

        QString pdfUrl;
        for (const pugi::xml_node link : entry.children("link")) {
            const QString titleAttr = QString::fromUtf8(link.attribute("title").as_string()).toLower();
            const QString typeAttr = QString::fromUtf8(link.attribute("type").as_string()).toLower();
            if (titleAttr == QLatin1String("pdf") || typeAttr == QLatin1String("application/pdf")) {
                pdfUrl = QString::fromUtf8(link.attribute("href").as_string()).trimmed();
                break;
            }
        }
        if (pdfUrl.isEmpty() && entryId.contains(QLatin1String("/abs/"))) {
            pdfUrl = entryId;
            pdfUrl.replace(QStringLiteral("/abs/"), QStringLiteral("/pdf/"));
        }

        QStringList authors;
        for (const pugi::xml_node author : entry.children("author")) {
            const QString name = QString::fromUtf8(author.child_value("name")).simplified();
            if (!name.isEmpty()) {
                authors.append(name);
            }
            if (authors.size() >= 3) {
                break;
            }
        }

        TorrentResult item;
        item.id = QStringLiteral("arxiv:") + entryId;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title =
            authors.isEmpty() ? rawTitle : QStringLiteral("%1 — %2").arg(rawTitle, authors.join(QStringLiteral(", ")));
        item.detailUrl = entryId;
        item.torrentDownloadUrl = pdfUrl;
        item.isDirectDownload = true;
        item.category = Category::Books;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(QString::fromUtf8(entry.child_value("published")));
        item.overview = QString::fromUtf8(entry.child_value("summary")).simplified().left(400);

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("PDF"));
        for (const pugi::xml_node cat : entry.children("category")) {
            const QString term = QString::fromUtf8(cat.attribute("term").as_string()).trimmed();
            if (!term.isEmpty()) {
                provider_utils::appendUniqueTag(item.extraTags, term);
                break;
            }
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

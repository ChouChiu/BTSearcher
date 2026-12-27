// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/StandardEbooksProvider.h"

#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <utility>

namespace btsearcher {

QString StandardEbooksProvider::id() const {
    return QString::fromLatin1(kId);
}

QString StandardEbooksProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString StandardEbooksProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> StandardEbooksProvider::supportedCategories() const {
    return {Category::Books};
}

QUrl StandardEbooksProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/ebooks?query=frankenstein"));
}

QUrl StandardEbooksProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = provider_utils::selectAsciiSearchTerm(query, 2);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/ebooks"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), term);
    url.setQuery(q);
    return url;
}

void StandardEbooksProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                    QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    http.get(url, options, context, [base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
        if (!res.has_value()) {
            cb(std::unexpected(
                QCoreApplication::translate("btsearcher::Providers", "Standard Ebooks request failed: %1")
                    .arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseSearchHtml(res->body, base));
    });
}

void StandardEbooksProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                            QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.torrentDownloadUrl.isEmpty() || item.detailUrl.trimmed().isEmpty()) {
        callback(item);
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    http.get(QUrl(item.detailUrl), options, context,
             [item, base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
                 if (!res.has_value() || !res->isSuccess()) {
                     cb(item);
                     return;
                 }
                 cb(parseDetailHtml(item, res->body, base));
             });
}

std::expected<QList<TorrentResult>, QString> StandardEbooksProvider::parseSearchHtml(const QByteArray& html,
                                                                                     const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse Standard Ebooks HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const HtmlNode& li : doc.select(QStringLiteral("ol.ebooks-list li"))) {
        const QString about = li.attr(QStringLiteral("about")).trimmed();
        const HtmlNode link = li.selectFirst(QStringLiteral(R"(a[property="schema:url"])"));
        const QString href = !about.isEmpty() ? about : link.attr(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            continue;
        }

        const HtmlNode titleNode = li.selectFirst(QStringLiteral(R"(span[property="schema:name"], p a)"));
        const QString title =
            titleNode.isValid() ? titleNode.trimmedText().simplified() : href.section(QLatin1Char('/'), -1);
        if (title.isEmpty()) {
            continue;
        }

        const HtmlNode authorNode = li.selectFirst(QStringLiteral(R"(p.author a, span[property="schema:author"])"));
        const QString author = authorNode.isValid() ? authorNode.trimmedText().simplified() : QString();

        TorrentResult item;
        item.id = QStringLiteral("standard_ebooks:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = author.isEmpty() ? title : QStringLiteral("%1 — %2").arg(title, author);
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.isDirectDownload = true;
        item.category = Category::Books;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("EPUB"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Public Domain"));

        if (const HtmlNode img = li.selectFirst(QStringLiteral("img[src]")); img.isValid()) {
            item.posterUrl = provider_utils::resolveUrl(base, img.attr(QStringLiteral("src")));
        }

        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString>
StandardEbooksProvider::parseDetailHtml(const TorrentResult& baseItem, const QByteArray& html, const QString& baseUrl) {
    TorrentResult updated = baseItem;
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    for (const HtmlNode& a : doc.select(QStringLiteral(R"(a[href$=".epub"])"))) {
        const QString href = a.attr(QStringLiteral("href")).trimmed();
        if (!href.contains(QLatin1String("kepub")) && !href.contains(QLatin1String("advanced"))) {
            updated.torrentDownloadUrl = provider_utils::resolveUrl(base, href);
            return updated;
        }
        if (updated.torrentDownloadUrl.isEmpty()) {
            updated.torrentDownloadUrl = provider_utils::resolveUrl(base, href);
        }
    }
    return updated;
}

} // namespace btsearcher

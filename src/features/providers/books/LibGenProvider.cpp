// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/LibGenProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {

QString LibGenProvider::id() const {
    return QString::fromLatin1(kId);
}

QString LibGenProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString LibGenProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> LibGenProvider::supportedCategories() const {
    return {Category::Books};
}

QUrl LibGenProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/index.php?req=dune&res=25"));
}

QUrl LibGenProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/index.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("req"), term);
    q.addQueryItem(QStringLiteral("res"), QStringLiteral("25"));
    url.setQuery(q);
    return url;
}

void LibGenProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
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
                QCoreApplication::translate("btsearcher::Providers", "LibGen request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseSearchHtml(res->body, base));
    });
}

void LibGenProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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
                 cb(parseAdsHtml(item, res->body, base));
             });
}

std::expected<QList<TorrentResult>, QString> LibGenProvider::parseSearchHtml(const QByteArray& html,
                                                                             const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse LibGen HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kMd5Re(R"((?i)md5=([0-9a-f]{32}))");

    QList<TorrentResult> results;
    for (const HtmlNode& row : doc.select(QStringLiteral("table#tablelibgen tbody tr, table tbody tr"))) {
        const HtmlNode adsLink = row.selectFirst(QStringLiteral(R"(a[href*="ads.php?md5="])"));
        if (!adsLink.isValid()) {
            continue;
        }

        const QList<HtmlNode> cells = row.select(QStringLiteral("td"));
        if (cells.size() < 8) {
            continue;
        }

        const QString adsHref = adsLink.attr(QStringLiteral("href")).trimmed();
        std::string md5Cap;
        if (!RE2::PartialMatch(adsHref.toStdString(), kMd5Re, &md5Cap)) {
            continue;
        }
        const QString md5 = QString::fromStdString(md5Cap).toLower();

        const HtmlNode editionLink = cells.at(0).selectFirst(QStringLiteral(R"(a[href*="edition.php"])"));
        QString title =
            editionLink.isValid() ? editionLink.trimmedText().simplified() : cells.at(0).trimmedText().simplified();
        if (title.isEmpty()) {
            continue;
        }

        const QString author = cells.at(1).trimmedText().simplified();
        const QString year = cells.at(3).trimmedText().simplified();
        const QString language = cells.at(4).trimmedText().simplified();
        const QString sizeText = cells.at(6).trimmedText().simplified();
        const QString ext = cells.at(7).trimmedText().simplified().toUpper();

        TorrentResult item;
        item.id = QStringLiteral("libgen:") + md5;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = author.isEmpty() ? title : QStringLiteral("%1 — %2").arg(title, author);
        item.detailUrl = provider_utils::resolveUrl(base, adsHref);
        item.isDirectDownload = true;
        item.category = Category::Books;
        item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(sizeText);

        if (!ext.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, ext);
        }
        if (!language.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, language);
        }
        if (!year.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, year);
        }

        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString> LibGenProvider::parseAdsHtml(const TorrentResult& baseItem,
                                                                   const QByteArray& html, const QString& baseUrl) {
    TorrentResult updated = baseItem;
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    if (const HtmlNode getLink = doc.selectFirst(QStringLiteral(R"(a[href*="get.php?md5="])")); getLink.isValid()) {
        updated.torrentDownloadUrl = provider_utils::resolveUrl(base, getLink.attr(QStringLiteral("href")));
    }
    return updated;
}

} // namespace btsearcher

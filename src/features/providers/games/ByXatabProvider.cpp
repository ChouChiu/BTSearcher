// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/ByXatabProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QSet>
#include <QUrlQuery>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {

QString ByXatabProvider::id() const {
    return QString::fromLatin1(kId);
}

QString ByXatabProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString ByXatabProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> ByXatabProvider::supportedCategories() const {
    return {Category::All, Category::Games};
}

bool ByXatabProvider::requiresAuth() const {
    return false;
}

QUrl ByXatabProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/index.php?do=search&subaction=search&story=witcher"));
}

QUrl ByXatabProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/index.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("do"), QStringLiteral("search"));
    q.addQueryItem(QStringLiteral("subaction"), QStringLiteral("search"));
    q.addQueryItem(QStringLiteral("story"), term);
    url.setQuery(q);
    return url;
}

void ByXatabProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));

    http.get(url, options, context,
             [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchHtml(response->body, base);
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

void ByXatabProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                     QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.torrentDownloadUrl.trimmed().isEmpty() || !item.magnetUri.trimmed().isEmpty()) {
        callback(item);
        return;
    }
    const QUrl detailUrl(item.detailUrl.trimmed());
    if (!detailUrl.isValid() || detailUrl.scheme().isEmpty()) {
        callback(item);
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));

    http.get(detailUrl, options, context,
             [item, base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response || !response->isSuccess()) {
                     cb(item);
                     return;
                 }
                 auto resolved = parseDetailHtml(item, response->body, base);
                 if (resolved) {
                     cb(std::move(*resolved));
                 } else {
                     cb(item);
                 }
             });
}

std::expected<QList<TorrentResult>, QString> ByXatabProvider::parseSearchHtml(const QByteArray& html,
                                                                              const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from ByXatab"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse ByXatab HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kSizeRe(R"((?i)([0-9]+(?:[.,][0-9]+)?\s*(?:GB|MB|TB|GiB|MiB|ГБ|МБ|ТБ)))");

    QList<TorrentResult> results;
    QSet<QString> seenUrls;

    const QList<HtmlNode> entries = doc.findByClass(QStringLiteral("entry"));
    auto collectEntry = [&](const HtmlNode& entry) {
        QString detailUrl;
        QString title;
        for (const HtmlNode& a : entry.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (!href.contains(QLatin1String("/games/"), Qt::CaseInsensitive)) {
                continue;
            }
            const QString text = a.trimmedText();
            if (!text.isEmpty()) {
                detailUrl = provider_utils::resolveUrl(base, href);
                title = text;
                break;
            }
        }
        if (detailUrl.isEmpty() || title.isEmpty() || seenUrls.contains(detailUrl)) {
            return;
        }
        seenUrls.insert(detailUrl);

        TorrentResult item;
        item.id = QStringLiteral("byxatab:") + detailUrl;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.category = Category::Games;

        const QString text = entry.trimmedText();
        std::string sizeCap;
        if (RE2::PartialMatch(text.toStdString(), kSizeRe, &sizeCap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }

        for (const HtmlNode& img : entry.findByTag(QStringLiteral("img"))) {
            const QString src = img.attr(QStringLiteral("src")).trimmed();
            if (!src.isEmpty() && !src.contains(QLatin1String("logo"), Qt::CaseInsensitive)) {
                item.posterUrl = provider_utils::resolveUrl(base, src);
                break;
            }
        }

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("ByXatab"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    };

    for (const HtmlNode& entry : entries) {
        collectEntry(entry);
    }

    if (results.isEmpty()) {
        for (const HtmlNode& a : doc.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            const QString title = a.trimmedText();
            if (href.contains(QLatin1String("/games/"), Qt::CaseInsensitive) && title.size() >= 3) {
                const QString detailUrl = provider_utils::resolveUrl(base, href);
                if (seenUrls.contains(detailUrl)) {
                    continue;
                }
                seenUrls.insert(detailUrl);

                TorrentResult item;
                item.id = QStringLiteral("byxatab:") + detailUrl;
                item.providerId = QString::fromLatin1(kId);
                item.providerName = QString::fromLatin1(kDisplayName);
                item.title = title;
                item.detailUrl = detailUrl;
                item.category = Category::Games;
                provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("ByXatab"));
                ReleaseMetadataParser::enrich(item);
                results.append(std::move(item));
            }
        }
    }

    return results;
}

std::expected<TorrentResult, QString> ByXatabProvider::parseDetailHtml(const TorrentResult& baseItem,
                                                                       const QByteArray& html, const QString& baseUrl) {
    TorrentResult updated = baseItem;
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    for (const HtmlNode& a : doc.findByTag(QStringLiteral("a"))) {
        const QString href = a.attr(QStringLiteral("href")).trimmed();
        if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive) ||
            href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)) {
            updated.torrentDownloadUrl = provider_utils::resolveUrl(base, href);
            break;
        }
    }

    if (updated.sizeBytes < 0) {
        static const RE2 kSizeRe(
            R"((?i)(?:Размер|Size)\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:GB|MB|TB|GiB|MiB|ГБ|МБ|ТБ)))");
        std::string sizeCap;
        if (RE2::PartialMatch(doc.root().trimmedText().toStdString(), kSizeRe, &sizeCap)) {
            updated.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }
    }

    ReleaseMetadataParser::enrich(updated);
    return updated;
}

} // namespace btsearcher

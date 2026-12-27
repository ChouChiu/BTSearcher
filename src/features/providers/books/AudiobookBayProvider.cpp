// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/AudiobookBayProvider.h"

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

QString AudiobookBayProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AudiobookBayProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AudiobookBayProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AudiobookBayProvider::supportedCategories() const {
    return {Category::Books, Category::Music};
}

QUrl AudiobookBayProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/?s=dune"));
}

QUrl AudiobookBayProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("s"), term);
    url.setQuery(q);
    return url;
}

void AudiobookBayProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                  QObject* context, SearchCallback callback) {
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
    const RequestOptions options = provider_utils::buildRequestOptions(config);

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

void AudiobookBayProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                          QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.magnetUri.trimmed().isEmpty()) {
        callback(item);
        return;
    }
    const QUrl detailUrl(item.detailUrl.trimmed());
    if (!detailUrl.isValid() || detailUrl.scheme().isEmpty()) {
        callback(item);
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config);
    http.get(detailUrl, options, context,
             [item, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response || !response->isSuccess()) {
                     cb(item);
                     return;
                 }
                 auto resolved = parseDetailHtml(item, response->body);
                 if (resolved) {
                     cb(std::move(*resolved));
                 } else {
                     cb(item);
                 }
             });
}

std::expected<QList<TorrentResult>, QString> AudiobookBayProvider::parseSearchHtml(const QByteArray& html,
                                                                                   const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from AudiobookBay"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse AudiobookBay HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kFileSizeRe(R"((?i)File\s*Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");

    QList<TorrentResult> results;
    const QList<HtmlNode> posts = doc.findByClass(QStringLiteral("post"));
    for (const HtmlNode& post : posts) {
        const QList<HtmlNode> titleDivs = post.findByClass(QStringLiteral("postTitle"));
        if (titleDivs.isEmpty()) {
            continue;
        }
        const QList<HtmlNode> links = titleDivs.first().findByTag(QStringLiteral("a"));
        if (links.isEmpty()) {
            continue;
        }

        const QString title = links.first().trimmedText();
        const QString href = links.first().attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }

        const QString detailUrl = provider_utils::resolveUrl(base, href);
        TorrentResult item;
        item.id = QStringLiteral("audiobookbay:") + detailUrl;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.category = Category::Books;

        const QString postText = post.trimmedText();
        std::string sizeCap;
        if (RE2::PartialMatch(postText.toStdString(), kFileSizeRe, &sizeCap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }

        const QList<HtmlNode> imgs = post.findByTag(QStringLiteral("img"));
        for (const HtmlNode& img : imgs) {
            const QString src = img.attr(QStringLiteral("src")).trimmed();
            if (!src.isEmpty() && !src.contains(QLatin1String("default_cover"), Qt::CaseInsensitive)) {
                item.posterUrl = provider_utils::resolveUrl(base, src);
                break;
            }
        }

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Audiobook"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString> AudiobookBayProvider::parseDetailHtml(const TorrentResult& baseItem,
                                                                            const QByteArray& html) {
    TorrentResult updated = baseItem;
    const std::string utf8 = html.toStdString();

    static const RE2 kHashRe(R"((?is)Info\s*Hash\s*:\s*</td\s*>\s*<td[^>]*>\s*([0-9a-fA-F]{40}))");
    std::string hashCap;
    if (RE2::PartialMatch(utf8, kHashRe, &hashCap)) {
        updated.infoHash = QString::fromStdString(hashCap).toLower();
        updated.magnetUri = buildMagnetUri(updated.infoHash, updated.title);
    }

    if (updated.sizeBytes < 0) {
        static const RE2 kSizeRe(R"((?is)Combined\s*File\s*Size\s*:\s*</td\s*>\s*<td[^>]*>([^<]+))");
        std::string sizeCap;
        if (RE2::PartialMatch(utf8, kSizeRe, &sizeCap)) {
            updated.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }
    }

    ReleaseMetadataParser::enrich(updated);
    return updated;
}

} // namespace btsearcher

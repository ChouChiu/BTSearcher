// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/PublicDomainTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>

#include <utility>

namespace btsearcher {
namespace {

QStringList tokenize(const QString& text) {
    QStringList tokens;
    QString cur;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber()) {
            cur.append(ch);
        } else if (!cur.isEmpty()) {
            tokens.append(cur);
            cur.clear();
        }
    }
    if (!cur.isEmpty()) {
        tokens.append(cur);
    }
    return tokens;
}

} // namespace

QString PublicDomainTorrentsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString PublicDomainTorrentsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString PublicDomainTorrentsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> PublicDomainTorrentsProvider::supportedCategories() const {
    return {Category::Movies};
}

QUrl PublicDomainTorrentsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/nshowcat.html?category=ALL"));
}

void PublicDomainTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                          QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }
    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url(base + QStringLiteral("/nshowcat.html?category=ALL"));
    const RequestOptions options = provider_utils::buildRequestOptions(config);

    http.get(url, options, context,
             [base, query, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 cb(parseCatalogHtml(response->body, base, query));
             });
}

std::expected<QList<TorrentResult>, QString> PublicDomainTorrentsProvider::parseCatalogHtml(const QByteArray& html,
                                                                                            const QString& baseUrl,
                                                                                            const SearchQuery& query) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers",
                                                           "Failed to parse Public Domain Torrents catalog HTML"));
    }

    const QStringList tokens = tokenize(query.queryText());
    if (tokens.isEmpty()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    const int maxResults = query.maxResultsPerProvider > 0 ? query.maxResultsPerProvider : 30;

    for (const HtmlNode& a : doc.select(QStringLiteral("a[href*='nshowmovie.html']"))) {
        const QString title = a.trimmedText().simplified();
        const QString href = a.attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }
        const QString lower = title.toLower();
        bool match = true;
        for (const QString& tok : tokens) {
            if (!lower.contains(tok)) {
                match = false;
                break;
            }
        }
        if (!match) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("pdt:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.category = Category::Movies;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Public Domain"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
        if (results.size() >= maxResults) {
            break;
        }
    }

    return results;
}

} // namespace btsearcher

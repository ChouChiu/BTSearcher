// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/music/OpenGameArtProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <utility>

namespace btsearcher {

QString OpenGameArtProvider::id() const {
    return QString::fromLatin1(kId);
}

QString OpenGameArtProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString OpenGameArtProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> OpenGameArtProvider::supportedCategories() const {
    return {Category::Music, Category::Games};
}

QUrl OpenGameArtProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/art-search-advanced?keys=music"));
}

QUrl OpenGameArtProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/art-search-advanced"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("keys"), query.queryText().trimmed());
    if (query.category == Category::Music) {
        uq.addQueryItem(QStringLiteral("field_art_type_tid[]"), QStringLiteral("12"));
        uq.addQueryItem(QStringLiteral("field_art_type_tid[]"), QStringLiteral("13"));
    }
    url.setQuery(uq);
    return url;
}

void OpenGameArtProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
                 cb(parseSearchHtml(response->body, base));
             });
}

std::expected<QList<TorrentResult>, QString> OpenGameArtProvider::parseSearchHtml(const QByteArray& html,
                                                                                  const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse OpenGameArt HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const HtmlNode& card : doc.select(QStringLiteral(".art-preview"))) {
        const HtmlNode link = card.selectFirst(QStringLiteral(".art-preview-title a[href]"));
        if (!link.isValid()) {
            continue;
        }
        const QString title = link.trimmedText().simplified();
        const QString href = link.attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("opengameart:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.category = Category::Music;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("CC / Open Asset"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/music/FreeMusicArchiveProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <utility>

namespace btsearcher {

QString FreeMusicArchiveProvider::id() const {
    return QString::fromLatin1(kId);
}

QString FreeMusicArchiveProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString FreeMusicArchiveProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> FreeMusicArchiveProvider::supportedCategories() const {
    return {Category::Music};
}

QUrl FreeMusicArchiveProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search?quicksearch=jazz"));
}

QUrl FreeMusicArchiveProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/search"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("quicksearch"), query.queryText().trimmed());
    url.setQuery(uq);
    return url;
}

void FreeMusicArchiveProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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
                 cb(parseSearchHtml(response->body, base));
             });
}

std::expected<QList<TorrentResult>, QString> FreeMusicArchiveProvider::parseSearchHtml(const QByteArray& html,
                                                                                       const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse Free Music Archive HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const HtmlNode& row : doc.select(QStringLiteral(".play-item"))) {
        const HtmlNode titleLink = row.selectFirst(QStringLiteral(".ptxt-track a[href]"));
        if (!titleLink.isValid()) {
            continue;
        }
        const QString track = titleLink.trimmedText().simplified();
        const QString href = titleLink.attr(QStringLiteral("href")).trimmed();
        if (track.isEmpty() || href.isEmpty()) {
            continue;
        }

        const HtmlNode artistNode = row.selectFirst(QStringLiteral(".ptxt-artist a"));
        const QString artist = artistNode.isValid() ? artistNode.trimmedText().simplified() : QString{};

        TorrentResult item;
        item.id = QStringLiteral("fma:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = artist.isEmpty() ? track : QStringLiteral("%1 - %2").arg(artist, track);
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.category = Category::Music;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Creative Commons"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/HShopProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QSet>
#include <QUrlQuery>

#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {

QString HShopProvider::id() const {
    return QString::fromLatin1(kId);
}

QString HShopProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString HShopProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> HShopProvider::supportedCategories() const {
    return {Category::Games};
}

QUrl HShopProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search/results?q=mario&qt=Text&l=5"));
}

QUrl HShopProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/search/results"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    q.addQueryItem(QStringLiteral("qt"), QStringLiteral("Text"));
    q.addQueryItem(QStringLiteral("l"), QStringLiteral("25"));
    url.setQuery(q);
    return url;
}

void HShopProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
                QCoreApplication::translate("btsearcher::Providers", "hShop request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseSearchHtml(res->body, base));
    });
}

void HShopProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> HShopProvider::parseSearchHtml(const QByteArray& html,
                                                                            const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse hShop HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kEntryHrefRe(R"(^/t/(\d+)$)");
    static const RE2 kSizeRe(R"(([0-9]+(?:\.[0-9]+)?\s*(?:KiB|MiB|GiB|KB|MB|GB)))");

    QSet<QString> seenIds;
    QList<TorrentResult> results;

    for (const HtmlNode& link : doc.select(QStringLiteral(R"(a[href^="/t/"])"))) {
        const QString href = link.attr(QStringLiteral("href")).trimmed();
        std::string entryId;
        if (!RE2::FullMatch(href.toStdString(), kEntryHrefRe, &entryId)) {
            continue;
        }
        const QString idStr = QString::fromStdString(entryId);
        if (seenIds.contains(idStr)) {
            continue;
        }

        const QString fullText = link.trimmedText().simplified();
        if (fullText.isEmpty()) {
            continue;
        }
        seenIds.insert(idStr);

        QString title = fullText;
        if (const HtmlNode heading = link.selectFirst(QStringLiteral("h2, h3, .title, .entry-title"));
            heading.isValid() && !heading.trimmedText().isEmpty()) {
            title = heading.trimmedText().simplified();
        }

        TorrentResult item;
        item.id = QStringLiteral("hshop:") + idStr;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.isDirectDownload = true;
        item.category = Category::Games;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("3DS"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("CIA"));

        std::string sizeCap;
        if (RE2::PartialMatch(fullText.toStdString(), kSizeRe, &sizeCap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }

        results.append(std::move(item));
        if (results.size() >= 30) {
            break;
        }
    }

    return results;
}

std::expected<TorrentResult, QString> HShopProvider::parseDetailHtml(const TorrentResult& baseItem,
                                                                     const QByteArray& html, const QString& baseUrl) {
    TorrentResult updated = baseItem;
    const QString text = QString::fromUtf8(html);
    static const RE2 kDlRe(R"((https?://download\d*\.erista\.me/content/\d+\?token=[A-Za-z0-9_-]+))");
    std::string cap;
    if (RE2::PartialMatch(text.toStdString(), kDlRe, &cap)) {
        updated.torrentDownloadUrl = QString::fromStdString(cap);
        return updated;
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (doc.isValid()) {
        const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
        for (const HtmlNode& a : doc.select(QStringLiteral(R"(a[href*="erista.me/content/"])"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (!href.contains(QLatin1String("/qr"))) {
                updated.torrentDownloadUrl = provider_utils::resolveUrl(base, href);
                break;
            }
        }
    }
    return updated;
}

} // namespace btsearcher

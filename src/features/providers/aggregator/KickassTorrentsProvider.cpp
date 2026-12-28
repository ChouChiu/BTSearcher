// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/KickassTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrl>

#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {
namespace {

Category mapKatCategory(const QString& rawCategory) {
    const QString lower = rawCategory.trimmed().toLower();
    if (lower.contains(QLatin1String("movie"))) {
        return Category::Movies;
    }
    if (lower.contains(QLatin1String("tv"))) {
        return Category::TV;
    }
    if (lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("book"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("application")) || lower.contains(QLatin1String("software"))) {
        return Category::Software;
    }
    return Category::Other;
}

int parseIntCell(const QString& text) {
    QString digits;
    for (const QChar ch : text) {
        if (ch.isDigit()) {
            digits.append(ch);
        }
    }
    bool ok = false;
    const int val = digits.toInt(&ok);
    return ok ? val : -1;
}

} // namespace

QString KickassTorrentsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString KickassTorrentsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString KickassTorrentsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> KickassTorrentsProvider::supportedCategories() const {
    return {Category::All,   Category::Movies, Category::TV,    Category::Anime,
            Category::Games, Category::Books,  Category::Music, Category::Software};
}

QUrl KickassTorrentsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/usearch/ubuntu/"));
}

QUrl KickassTorrentsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(term));
    return QUrl(base + QStringLiteral("/usearch/") + encoded + QLatin1Char('/'));
}

void KickassTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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
                 if (response->statusCode == 404) {
                     cb(QList<TorrentResult>{});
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

std::expected<QList<TorrentResult>, QString> KickassTorrentsProvider::parseSearchHtml(const QByteArray& html,
                                                                                      const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse KickassTorrents HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const HtmlNode& row : doc.select(QStringLiteral("tr.odd, tr.even"))) {
        const HtmlNode titleLink = row.selectFirst(QStringLiteral("a.cellMainLink"));
        if (!titleLink.isValid()) {
            continue;
        }
        const QString title = titleLink.trimmedText().simplified();
        const QString href = titleLink.attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }

        const QList<HtmlNode> cells = row.select(QStringLiteral("td"));
        qint64 sizeBytes = -1;
        int seeders = -1;
        int leechers = -1;

        if (cells.size() >= 2) {
            sizeBytes = ReleaseMetadataParser::parseSizeToBytes(cells.at(1).trimmedText().simplified());
        }
        if (const HtmlNode seedCell = row.selectFirst(QStringLiteral("td.green")); seedCell.isValid()) {
            seeders = parseIntCell(seedCell.trimmedText());
        } else if (cells.size() >= 5) {
            seeders = parseIntCell(cells.at(4).trimmedText());
        }
        if (const HtmlNode leechCell = row.selectFirst(QStringLiteral("td.red")); leechCell.isValid()) {
            leechers = parseIntCell(leechCell.trimmedText());
        } else if (cells.size() >= 6) {
            leechers = parseIntCell(cells.at(5).trimmedText());
        }

        Category category = Category::Other;
        if (const HtmlNode catLink = row.selectFirst(QStringLiteral("strong a[href]")); catLink.isValid()) {
            category = mapKatCategory(catLink.trimmedText());
        }

        TorrentResult item;
        item.id = QStringLiteral("katcr:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.category = category;
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

QString KickassTorrentsProvider::extractMagnetFromDetailHtml(const QByteArray& html) {
    static const RE2 kMagnetRe(R"((magnet:\?xt=urn:btih:[A-Za-z0-9]{32,40}[^"'\s<>]*))");
    std::string cap;
    if (RE2::PartialMatch(std::string_view(html.constData(), static_cast<std::size_t>(html.size())), kMagnetRe, &cap)) {
        return QString::fromStdString(cap).replace(QLatin1String("&amp;"), QLatin1String("&"));
    }
    return {};
}

void KickassTorrentsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                             QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.magnetUri.isEmpty() || item.detailUrl.isEmpty()) {
        ISiteProvider::resolveDetails(item, config, http, context, std::move(callback));
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config);
    http.get(QUrl(item.detailUrl), options, context,
             [resolved = item, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response || !response->isSuccess()) {
                     cb(std::move(resolved));
                     return;
                 }
                 const QString magnet = extractMagnetFromDetailHtml(response->body);
                 if (!magnet.isEmpty()) {
                     resolved.magnetUri = magnet;
                     resolved.infoHash = extractInfoHashFromMagnet(magnet);
                 }
                 cb(std::move(resolved));
             });
}

} // namespace btsearcher

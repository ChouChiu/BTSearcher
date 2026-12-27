// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/music/MetalTrackerProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {

QString MetalTrackerProvider::id() const {
    return QString::fromLatin1(kId);
}

QString MetalTrackerProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString MetalTrackerProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> MetalTrackerProvider::supportedCategories() const {
    return {Category::All, Category::Music};
}

bool MetalTrackerProvider::requiresAuth() const {
    return false;
}

QUrl MetalTrackerProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/torrents/search.html?search=metallica"));
}

QUrl MetalTrackerProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = provider_utils::selectAsciiSearchTerm(query, 2);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/torrents/search.html"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("search"), term);
    url.setQuery(q);
    return url;
}

void MetalTrackerProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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
            cb(std::unexpected(QStringLiteral("Metal-Tracker request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseSearchHtml(res->body, base));
    });
}

void MetalTrackerProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                          QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.torrentDownloadUrl.isEmpty() || !item.magnetUri.isEmpty() || item.detailUrl.trimmed().isEmpty()) {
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

std::expected<QList<TorrentResult>, QString> MetalTrackerProvider::parseSearchHtml(const QByteArray& html,
                                                                                   const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse Metal-Tracker HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kSizeRe(R"((?i)Size:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kFormatRe(R"((?i)Format:\s*([A-Za-z0-9+/ .-]{2,24}))");
    static const RE2 kYearRe(R"((?i)Year:\s*(\d{4}))");

    QList<TorrentResult> results;
    for (const HtmlNode& card : doc.select(QStringLiteral("div.smallalbum"))) {
        const HtmlNode titleNode = card.selectFirst(QStringLiteral("h3"));
        const HtmlNode linkNode = card.selectFirst(QStringLiteral(R"(a[href*="/torrents/"])"));
        const QString title =
            titleNode.isValid() ? titleNode.trimmedText() : linkNode.attr(QStringLiteral("title")).trimmed();
        const QString href = linkNode.attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }

        const QString rawId = card.attr(QStringLiteral("id")).trimmed();
        TorrentResult item;
        item.id = QStringLiteral("metaltracker:") + (!rawId.isEmpty() ? rawId : href);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.category = Category::Music;

        if (const HtmlNode img = card.selectFirst(QStringLiteral("img[src]")); img.isValid()) {
            item.posterUrl = provider_utils::resolveUrl(base, img.attr(QStringLiteral("src")));
        }

        if (const HtmlNode green = card.selectFirst(QStringLiteral(R"(div.peersinfo font[color="green"])"));
            green.isValid()) {
            bool ok = false;
            const int v = green.trimmedText().toInt(&ok);
            if (ok) {
                item.seeders = v;
            }
        }
        if (const HtmlNode red = card.selectFirst(QStringLiteral(R"(div.peersinfo font[color="red"])"));
            red.isValid()) {
            bool ok = false;
            const int v = red.trimmedText().toInt(&ok);
            if (ok) {
                item.leechers = v;
            }
        }

        const std::string cardText = card.innerText().toStdString();
        std::string cap;
        if (RE2::PartialMatch(cardText, kSizeRe, &cap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(cap));
        }
        if (RE2::PartialMatch(cardText, kFormatRe, &cap)) {
            provider_utils::appendUniqueTag(item.extraTags, QString::fromStdString(cap).trimmed());
        }
        if (RE2::PartialMatch(cardText, kYearRe, &cap)) {
            provider_utils::appendUniqueTag(item.extraTags, QString::fromStdString(cap));
        }

        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString>
MetalTrackerProvider::parseDetailHtml(const TorrentResult& baseItem, const QByteArray& html, const QString& baseUrl) {
    TorrentResult updated = baseItem;
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    if (const HtmlNode dl = doc.selectFirst(QStringLiteral(R"(a[href*="/torrents/download/id/"])")); dl.isValid()) {
        updated.torrentDownloadUrl = provider_utils::resolveUrl(base, dl.attr(QStringLiteral("href")));
    }
    if (updated.magnetUri.isEmpty()) {
        updated.magnetUri = provider_utils::extractMagnetFromText(QString::fromUtf8(html));
        if (!updated.magnetUri.isEmpty()) {
            updated.infoHash = provider_utils::extractInfoHashFromMagnet(updated.magnetUri);
        }
    }
    return updated;
}

} // namespace btsearcher

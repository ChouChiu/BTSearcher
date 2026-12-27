// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/ByXatabProvider.h"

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
namespace {

bool isValidPosterSrc(const QString& src) {
    if (src.isEmpty()) {
        return false;
    }
    const QString lower = src.toLower();
    return !lower.contains(QLatin1String("logo")) && !lower.contains(QLatin1String("404.")) &&
           !lower.contains(QLatin1String("/templates/"));
}

qint64 extractGameSizeFromText(const QString& text) {
    static const RE2 kSizeRe(R"((?i)([0-9]+(?:[.,][0-9]+)?\s*(?:GB|MB|TB|GiB|MiB|ГБ|МБ|ТБ)))");
    std::string sizeCap;
    if (RE2::PartialMatch(text.toStdString(), kSizeRe, &sizeCap)) {
        return ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
    }
    return -1;
}

} // namespace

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
    return {Category::Games};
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
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from ByXatab"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse ByXatab HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));

    QList<TorrentResult> results;
    QSet<QString> seenUrls;

    // Current ByXatab DLE grid layout: <a href="/games/..." class="item grid-item ...">
    const QList<HtmlNode> gridItems = doc.findByClass(QStringLiteral("grid-item"));
    for (const HtmlNode& card : gridItems) {
        QString href = card.attr(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            for (const HtmlNode& a : card.findByTag(QStringLiteral("a"))) {
                const QString cand = a.attr(QStringLiteral("href")).trimmed();
                if (cand.contains(QLatin1String("/games/"), Qt::CaseInsensitive)) {
                    href = cand;
                    break;
                }
            }
        }
        if (!href.contains(QLatin1String("/games/"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString detailUrl = provider_utils::resolveUrl(base, href);
        if (detailUrl.isEmpty() || seenUrls.contains(detailUrl)) {
            continue;
        }

        QString title;
        if (const HtmlNode titleNode = card.findFirstByClass(QStringLiteral("item__title")); titleNode.isValid()) {
            title = titleNode.trimmedText().simplified();
        }
        QString posterUrl;
        const HtmlNode imgContainer = card.findFirstByClass(QStringLiteral("item__img"));
        const QList<HtmlNode> imgs = imgContainer.isValid() ? imgContainer.findByTag(QStringLiteral("img"))
                                                            : card.findByTag(QStringLiteral("img"));
        for (const HtmlNode& img : imgs) {
            const QString src = img.attr(QStringLiteral("src")).trimmed();
            if (isValidPosterSrc(src)) {
                posterUrl = provider_utils::resolveUrl(base, src);
                if (title.isEmpty()) {
                    title = img.attr(QStringLiteral("alt")).trimmed().simplified();
                }
                break;
            }
        }
        if (title.isEmpty()) {
            title = card.trimmedText().simplified();
        }
        if (title.isEmpty()) {
            continue;
        }
        seenUrls.insert(detailUrl);

        TorrentResult item;
        item.id = QStringLiteral("byxatab:") + detailUrl;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.posterUrl = posterUrl;
        item.category = Category::Games;

        QStringList overviewParts;
        if (const HtmlNode metaNode = card.findFirstByClass(QStringLiteral("item__meta")); metaNode.isValid()) {
            for (const HtmlNode& span : metaNode.findByTag(QStringLiteral("span"))) {
                const QString metaText = span.trimmedText().simplified();
                if (metaText.isEmpty()) {
                    continue;
                }
                const qint64 bytes = extractGameSizeFromText(metaText);
                if (bytes > 0 && item.sizeBytes < 0) {
                    item.sizeBytes = bytes;
                } else {
                    appendUniqueCaseInsensitive(item.extraTags, metaText);
                }
            }
        }
        if (const HtmlNode yearNode = card.findFirstByClass(QStringLiteral("item__meta3")); yearNode.isValid()) {
            const QString yearText = yearNode.trimmedText().simplified();
            if (!yearText.isEmpty()) {
                overviewParts.append(yearText);
            }
        }
        if (const HtmlNode dataNode = card.findFirstByClass(QStringLiteral("item__data")); dataNode.isValid()) {
            const QString dataText = dataNode.trimmedText().simplified();
            if (!dataText.isEmpty()) {
                overviewParts.append(dataText);
            }
        }
        if (item.sizeBytes < 0) {
            item.sizeBytes = extractGameSizeFromText(card.trimmedText());
        }
        if (!overviewParts.isEmpty()) {
            item.overview = overviewParts.join(QStringLiteral(" · "));
        }

        appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("ByXatab"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    // Legacy .entry layout fallback
    if (results.isEmpty()) {
        const QList<HtmlNode> entries = doc.findByClass(QStringLiteral("entry"));
        for (const HtmlNode& entry : entries) {
            QString detailUrl;
            QString title;
            for (const HtmlNode& a : entry.findByTag(QStringLiteral("a"))) {
                const QString href = a.attr(QStringLiteral("href")).trimmed();
                if (!href.contains(QLatin1String("/games/"), Qt::CaseInsensitive)) {
                    continue;
                }
                const QString text = a.trimmedText().simplified();
                if (!text.isEmpty()) {
                    detailUrl = provider_utils::resolveUrl(base, href);
                    title = text;
                    break;
                }
            }
            if (detailUrl.isEmpty() || title.isEmpty() || seenUrls.contains(detailUrl)) {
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
            item.sizeBytes = extractGameSizeFromText(entry.trimmedText());

            for (const HtmlNode& img : entry.findByTag(QStringLiteral("img"))) {
                const QString src = img.attr(QStringLiteral("src")).trimmed();
                if (isValidPosterSrc(src)) {
                    item.posterUrl = provider_utils::resolveUrl(base, src);
                    break;
                }
            }

            appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("ByXatab"));
            ReleaseMetadataParser::enrich(item);
            results.append(std::move(item));
        }
    }

    // Generic link fallback if site theme changes again
    if (results.isEmpty()) {
        for (const HtmlNode& a : doc.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            const QString title = a.trimmedText().simplified();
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
                appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("ByXatab"));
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

    if (updated.posterUrl.isEmpty()) {
        for (const HtmlNode& img : doc.findByTag(QStringLiteral("img"))) {
            const QString src = img.attr(QStringLiteral("src")).trimmed();
            if (isValidPosterSrc(src) && src.contains(QLatin1String("/uploads/posts/"), Qt::CaseInsensitive)) {
                updated.posterUrl = provider_utils::resolveUrl(base, src);
                break;
            }
        }
    }

    if (updated.sizeBytes < 0) {
        // Current ByXatab detail page puts actual game size in the first .item__meta badge (e.g. "44.6 gb")
        const HtmlNode metaNode = doc.findFirstByClass(QStringLiteral("item__meta"));
        if (metaNode.isValid()) {
            const qint64 bytes = extractGameSizeFromText(metaNode.trimmedText());
            if (bytes > 0) {
                updated.sizeBytes = bytes;
            }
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

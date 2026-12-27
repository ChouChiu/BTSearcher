// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/AnimeToshoProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

QDateTime parseAnimeToshoDate(const QString& titleAttr) {
    static const RE2 kDateRe(R"((\d{2}/\d{2}/\d{4}\s+\d{2}:\d{2}))");
    std::string cap;
    if (!RE2::PartialMatch(titleAttr.toStdString(), kDateRe, &cap)) {
        return {};
    }
    const QDateTime dt = QDateTime::fromString(QString::fromStdString(cap), QStringLiteral("dd/MM/yyyy HH:mm"));
    if (!dt.isValid()) {
        return {};
    }
    return QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
}

qint64 parseAnimeToshoBytes(const QString& titleAttr, const QString& textFallback) {
    static const RE2 kBytesRe(R"(Total file size:\s*([0-9,]+)\s*bytes)");
    std::string cap;
    if (RE2::PartialMatch(titleAttr.toStdString(), kBytesRe, &cap)) {
        QString digits = QString::fromStdString(cap);
        digits.remove(QLatin1Char(','));
        bool ok = false;
        const qint64 bytes = digits.toLongLong(&ok);
        if (ok && bytes > 0) {
            return bytes;
        }
    }
    return ReleaseMetadataParser::parseSizeToBytes(textFallback.trimmed());
}

} // namespace

QString AnimeToshoProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AnimeToshoProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AnimeToshoProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AnimeToshoProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool AnimeToshoProvider::requiresAuth() const {
    return false;
}

QUrl AnimeToshoProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search?q=frieren"));
}

QString AnimeToshoProvider::selectSearchTerm(const SearchQuery& query) {
    return AnimeRssProvider::selectSearchTerm(query, true);
}

QUrl AnimeToshoProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    url.setQuery(q);
    return url;
}

void AnimeToshoProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

void AnimeToshoProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                        QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (!callback) {
        return;
    }
    TorrentResult resolved = item;
    if (resolved.magnetUri.isEmpty() && !resolved.infoHash.isEmpty()) {
        resolved.magnetUri = buildMagnetUri(resolved.infoHash, resolved.title);
    }
    callback(std::move(resolved));
}

std::expected<QList<TorrentResult>, QString> AnimeToshoProvider::parseSearchHtml(const QByteArray& html,
                                                                                 const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from AnimeTosho"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse AnimeTosho HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kPeersRe(R"(Seeders:\s*(\d+)\s*/\s*Leechers:\s*(\d+))");

    QList<TorrentResult> results;
    const QList<HtmlNode> entries = doc.findByClass(QStringLiteral("home_list_entry"));
    for (const HtmlNode& entry : entries) {
        const HtmlNode linkDiv = entry.findFirstByClass(QStringLiteral("link"));
        if (!linkDiv.isValid()) {
            continue;
        }
        const HtmlNode titleLink = linkDiv.findFirstByTag(QStringLiteral("a"));
        if (!titleLink.isValid()) {
            continue;
        }

        const QString title = titleLink.trimmedText().simplified();
        const QString detailUrl = provider_utils::resolveUrl(base, titleLink.attr(QStringLiteral("href")));
        if (title.isEmpty()) {
            continue;
        }

        QDateTime uploadTime;
        if (const HtmlNode dateDiv = entry.findFirstByClass(QStringLiteral("date")); dateDiv.isValid()) {
            uploadTime = parseAnimeToshoDate(dateDiv.attr(QStringLiteral("title")));
        }

        qint64 sizeBytes = -1;
        if (const HtmlNode sizeDiv = entry.findFirstByClass(QStringLiteral("size")); sizeDiv.isValid()) {
            sizeBytes = parseAnimeToshoBytes(sizeDiv.attr(QStringLiteral("title")), sizeDiv.trimmedText());
        }

        QString magnetUri;
        QString torrentDownloadUrl;
        QString infoHash;
        int seeders = -1;
        int leechers = -1;
        QString seriesName;

        if (const HtmlNode linksDiv = entry.findFirstByClass(QStringLiteral("links")); linksDiv.isValid()) {
            if (const HtmlNode seriesSpan = linksDiv.findFirstByClass(QStringLiteral("serieslink"));
                seriesSpan.isValid()) {
                seriesName = seriesSpan.trimmedText().simplified();
            }

            for (const HtmlNode& a : linksDiv.findByTag(QStringLiteral("a"))) {
                const QString href = a.attr(QStringLiteral("href")).trimmed();
                if (href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                    if (magnetUri.isEmpty()) {
                        magnetUri = href;
                    }
                } else if (torrentDownloadUrl.isEmpty() && a.hasClass(QStringLiteral("dllink")) &&
                           (href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                            a.trimmedText().compare(QLatin1String("Torrent"), Qt::CaseInsensitive) == 0)) {
                    torrentDownloadUrl = provider_utils::resolveUrl(base, href);
                }
            }

            for (const HtmlNode& span : linksDiv.findByTag(QStringLiteral("span"))) {
                const QString spanTitle = span.attr(QStringLiteral("title"));
                if (spanTitle.isEmpty()) {
                    continue;
                }
                std::string sCap;
                std::string lCap;
                if (RE2::PartialMatch(spanTitle.toStdString(), kPeersRe, &sCap, &lCap)) {
                    seeders = QString::fromStdString(sCap).toInt();
                    leechers = QString::fromStdString(lCap).toInt();
                    break;
                }
            }
        }

        if (!magnetUri.isEmpty()) {
            infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri));
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!detailUrl.isEmpty()) {
            idKey = detailUrl;
        }

        TorrentResult item;
        item.id = QStringLiteral("animetosho:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = magnetUri;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.infoHash = infoHash;
        item.category = Category::Anime;
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;
        if (!seriesName.isEmpty()) {
            item.overview = seriesName;
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/DmhyProvider.h"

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

Category mapDmhyCategory(const QString& categoryText) {
    const QString trimmed = categoryText.trimmed();
    if (trimmed.isEmpty()) {
        return Category::Anime;
    }
    const QString lower = trimmed.toLower();
    if (trimmed.contains(QStringLiteral("漫畫")) || trimmed.contains(QStringLiteral("漫画")) ||
        trimmed.contains(QStringLiteral("小說")) || trimmed.contains(QStringLiteral("小说")) ||
        trimmed.contains(QStringLiteral("畫集")) || trimmed.contains(QStringLiteral("画集")) ||
        trimmed.contains(QStringLiteral("圖書")) || trimmed.contains(QStringLiteral("图书")) ||
        trimmed.contains(QStringLiteral("原版")) || lower.contains(QLatin1String("manga")) ||
        lower.contains(QLatin1String("comic"))) {
        return Category::Books;
    }
    if (trimmed.contains(QStringLiteral("音樂")) || trimmed.contains(QStringLiteral("音乐")) ||
        lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("ost"))) {
        return Category::Music;
    }
    if (trimmed.contains(QStringLiteral("遊戲")) || trimmed.contains(QStringLiteral("游戏")) ||
        lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }
    if (trimmed.contains(QStringLiteral("日劇")) || trimmed.contains(QStringLiteral("日剧")) ||
        trimmed.contains(QStringLiteral("特攝")) || trimmed.contains(QStringLiteral("特摄")) ||
        trimmed.contains(QStringLiteral("真人")) || lower.contains(QLatin1String("drama"))) {
        return Category::MoviesTV;
    }
    if (trimmed.contains(QStringLiteral("軟件")) || trimmed.contains(QStringLiteral("软件"))) {
        return Category::Software;
    }
    return Category::Anime;
}

QDateTime parseDmhyDateTime(const QString& raw) {
    static const RE2 kDateRe(R"((\d{4}/\d{2}/\d{2}\s+\d{2}:\d{2}))");
    std::string cap;
    if (!RE2::PartialMatch(raw.toStdString(), kDateRe, &cap)) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(QString::fromStdString(cap), QStringLiteral("yyyy/MM/dd HH:mm"));
    if (!dt.isValid()) {
        return {};
    }
    dt.setTimeZone(QTimeZone::fromSecondsAheadOfUtc(8 * 3600));
    return dt.toUTC();
}

int parseIntCell(const QString& text) {
    const QString cleaned = text.trimmed();
    if (cleaned.isEmpty() || cleaned == QLatin1String("-")) {
        return -1;
    }
    bool ok = false;
    const int val = cleaned.toInt(&ok);
    return (ok && val >= 0) ? val : -1;
}

} // namespace

QString DmhyProvider::id() const {
    return QString::fromLatin1(kId);
}

QString DmhyProvider::displayName() const {
    return QString::fromUtf8(kDisplayName);
}

QString DmhyProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> DmhyProvider::supportedCategories() const {
    return {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games, Category::MoviesTV};
}

bool DmhyProvider::requiresAuth() const {
    return false;
}

QUrl DmhyProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/topics/list?keyword=anime"));
}

QUrl DmhyProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/topics/list"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("keyword"), term);
    url.setQuery(q);
    return url;
}

void DmhyProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromUtf8(kDisplayName), *response)));
                     return;
                 }

                 const QByteArray prefix = response->body.left(256).trimmed().toLower();
                 std::expected<QList<TorrentResult>, QString> parsed;
                 if (prefix.startsWith("<?xml") || prefix.contains("<rss")) {
                     parsed = AnimeRssProvider::parseRssXml(response->body, QString::fromLatin1(kId),
                                                            QString::fromUtf8(kDisplayName), base);
                 } else {
                     parsed = parseSearchHtml(response->body, base);
                 }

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

void DmhyProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> DmhyProvider::parseSearchHtml(const QByteArray& html,
                                                                           const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from DMHY"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse DMHY HTML"));
    }

    const HtmlNode table = doc.findById(QStringLiteral("topic_list"));
    if (!table.isValid()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    const QList<HtmlNode> rows = table.findByTag(QStringLiteral("tr"));
    for (const HtmlNode& row : rows) {
        const QList<HtmlNode> cells = row.findByTag(QStringLiteral("td"));
        if (cells.size() < 5) {
            continue;
        }

        const QDateTime uploadTime = parseDmhyDateTime(cells.at(0).trimmedText());
        const QString categoryText = cells.at(1).trimmedText().simplified();

        const HtmlNode& titleCell = cells.at(2);
        QString teamName;
        const HtmlNode tagSpan = titleCell.findFirstByClass(QStringLiteral("tag"));
        if (tagSpan.isValid()) {
            teamName = tagSpan.trimmedText().simplified();
        }

        QString title;
        QString detailUrl;
        for (const HtmlNode& link : titleCell.findByTag(QStringLiteral("a"))) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.contains(QLatin1String("/topics/view/"))) {
                title = link.trimmedText().simplified();
                detailUrl = provider_utils::resolveUrl(base, href);
                break;
            }
        }
        if (title.isEmpty()) {
            continue;
        }

        QString magnetUri;
        QString infoHash;
        const HtmlNode& magnetCell = cells.at(3);
        for (const HtmlNode& link : magnetCell.findByTag(QStringLiteral("a"))) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                magnetUri = href;
            }
            const QString dataMagnet = link.attr(QStringLiteral("data-magnet")).trimmed();
            if (infoHash.isEmpty() && dataMagnet.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(dataMagnet));
                if (magnetUri.isEmpty()) {
                    magnetUri = dataMagnet;
                }
            }
        }
        if (infoHash.isEmpty() && !magnetUri.isEmpty()) {
            infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri));
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        const qint64 sizeBytes = ReleaseMetadataParser::parseSizeToBytes(cells.at(4).trimmedText().simplified());
        const int seeders = cells.size() > 5 ? parseIntCell(cells.at(5).trimmedText()) : -1;
        const int leechers = cells.size() > 6 ? parseIntCell(cells.at(6).trimmedText()) : -1;
        const QString uploader = cells.size() > 8 ? cells.at(8).trimmedText().simplified() : QString();

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!detailUrl.isEmpty()) {
            idKey = detailUrl;
        }

        TorrentResult item;
        item.id = QStringLiteral("dmhy:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromUtf8(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = magnetUri;
        item.infoHash = infoHash;
        item.category = mapDmhyCategory(categoryText);
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;
        if (!uploader.isEmpty()) {
            item.overview = uploader;
        }
        if (!categoryText.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, categoryText);
        }

        ReleaseMetadataParser::enrich(item);
        if (item.releaseGroup.isEmpty() && !teamName.isEmpty()) {
            item.releaseGroup = teamName;
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

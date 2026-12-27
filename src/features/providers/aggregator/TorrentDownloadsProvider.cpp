// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/TorrentDownloadsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

bool hasAsciiAlnum(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
            (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            ++count;
        }
    }
    return count >= 2;
}

Category mapTdCategory(const QString& catText) {
    const QString lower = catText.trimmed().toLower();
    if (lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("tv"))) {
        return Category::MoviesTV;
    }
    if (lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("music"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app"))) {
        return Category::Software;
    }
    return Category::Other;
}

} // namespace

QString TorrentDownloadsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString TorrentDownloadsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString TorrentDownloadsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> TorrentDownloadsProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool TorrentDownloadsProvider::requiresAuth() const {
    return false;
}

QUrl TorrentDownloadsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/rss.xml?type=search&search=ubuntu"));
}

QString TorrentDownloadsProvider::selectSearchTerm(const SearchQuery& query) {
    QString primary = query.queryText().trimmed();
    if (hasAsciiAlnum(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        QString orig = query.metadata->originalTitle.trimmed();
        if (hasAsciiAlnum(orig)) {
            return orig;
        }
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            if (hasAsciiAlnum(trimmed)) {
                return trimmed;
            }
        }
    }
    return {};
}

QUrl TorrentDownloadsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/rss.xml"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("search"));
    q.addQueryItem(QStringLiteral("search"), term);
    url.setQuery(q);
    return url;
}

void TorrentDownloadsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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
                 auto parsed = parseRssXml(response->body, base);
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

void TorrentDownloadsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> TorrentDownloadsProvider::parseRssXml(const QByteArray& xml,
                                                                                   const QString& baseUrl) {
    QByteArray cleanXml = xml.trimmed();
    if (cleanXml.isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from TorrentDownloads"));
    }

    const qsizetype closeIdx = cleanXml.indexOf("</rss>");
    if (closeIdx >= 0) {
        cleanXml.truncate(closeIdx + 6);
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes =
        doc.load_buffer(cleanXml.constData(), static_cast<std::size_t>(cleanXml.size()));
    if (!parseRes) {
        return std::unexpected(QStringLiteral("Failed to parse TorrentDownloads RSS XML: %1")
                                   .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid TorrentDownloads RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString detailUrl = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        const QString categoryText = QString::fromUtf8(itemNode.child_value("category")).trimmed();
        const QString sizeText = QString::fromUtf8(itemNode.child_value("size")).trimmed();
        const QString seedText = QString::fromUtf8(itemNode.child_value("seeders")).trimmed();
        const QString leechText = QString::fromUtf8(itemNode.child_value("leechers")).trimmed();
        const QString infoHash = normalizeInfoHash(QString::fromUtf8(itemNode.child_value("info_hash")).trimmed());

        if (infoHash.isEmpty() && detailUrl.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("torrentdownloads:") + (!infoHash.isEmpty() ? infoHash : detailUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            item.magnetUri = buildMagnetUri(infoHash, title);
        }
        item.category = mapTdCategory(categoryText);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);

        bool sizeOk = false;
        const qint64 rawBytes = sizeText.toLongLong(&sizeOk);
        item.sizeBytes = (sizeOk && rawBytes >= 0) ? rawBytes : ReleaseMetadataParser::parseSizeToBytes(sizeText);

        bool seedOk = false;
        if (const int s = seedText.toInt(&seedOk); seedOk && s >= 0) {
            item.seeders = s;
        }
        bool leechOk = false;
        if (const int l = leechText.toInt(&leechOk); leechOk && l >= 0) {
            item.leechers = l;
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

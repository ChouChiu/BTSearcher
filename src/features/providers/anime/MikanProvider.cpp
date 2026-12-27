// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/MikanProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

qint64 parsePositiveInt64(const char* rawText) {
    if (rawText == nullptr || rawText[0] == '\0') {
        return -1;
    }
    bool ok = false;
    const qint64 value = QString::fromUtf8(rawText).trimmed().toLongLong(&ok);
    return (ok && value >= 0) ? value : -1;
}

} // namespace

QString MikanProvider::id() const {
    return QStringLiteral("mikan");
}

QString MikanProvider::displayName() const {
    return QStringLiteral("Mikan");
}

QString MikanProvider::defaultBaseUrl() const {
    return QStringLiteral("https://mikanani.me");
}

QList<Category> MikanProvider::supportedCategories() const {
    return {Category::Anime};
}

QUrl MikanProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://mikanani.me"));
    QUrl url(base + QStringLiteral("/RSS/Search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("searchstr"), query.queryText().trimmed());
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> MikanProvider::parseRssXml(const QByteArray& xml, const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty RSS response from Mikan"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse Mikan RSS XML: %1")
                                   .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid Mikan RSS XML: missing <channel> element"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://mikanani.me"));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString link = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();

        const pugi::xml_node enclosure = itemNode.child("enclosure");
        const QString enclosureUrl =
            provider_utils::resolveUrl(base, QString::fromUtf8(enclosure.attribute("url").value()));
        qint64 sizeBytes = parsePositiveInt64(enclosure.attribute("length").value());

        const pugi::xml_node torrentNode = itemNode.child("torrent");
        if (sizeBytes < 0 && torrentNode) {
            sizeBytes = parsePositiveInt64(torrentNode.child_value("contentLength"));
        }

        QString pubDateStr;
        if (torrentNode) {
            pubDateStr = QString::fromUtf8(torrentNode.child_value("pubDate")).trimmed();
        }
        if (pubDateStr.isEmpty()) {
            pubDateStr = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        }

        QString detailUrl = link;
        if (detailUrl.isEmpty() && torrentNode) {
            detailUrl = provider_utils::resolveUrl(base, QString::fromUtf8(torrentNode.child_value("link")));
        }

        QString infoHash = provider_utils::extractHexHashFromText(enclosureUrl);
        if (infoHash.isEmpty()) {
            infoHash = provider_utils::extractHexHashFromText(detailUrl);
        }
        if (infoHash.isEmpty()) {
            infoHash = provider_utils::extractHexHashFromText(guid);
        }

        QString idSuffix = infoHash;
        if (idSuffix.isEmpty()) {
            idSuffix = !detailUrl.isEmpty() ? detailUrl : title;
        }

        TorrentResult item;
        item.id = QStringLiteral("mikan:") + idSuffix;
        item.providerId = QStringLiteral("mikan");
        item.providerName = QStringLiteral("Mikan");
        item.title = title;
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = enclosureUrl;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.category = Category::Anime;
        item.sizeBytes = sizeBytes;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDateStr);

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void MikanProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                           SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::Anime) {
        callback(QList<TorrentResult>{});
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = provider_utils::buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, options, context,
             [base, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, resp)));
                     return;
                 }

                 auto parsed = parseRssXml(resp.body, base);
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

} // namespace btsearcher

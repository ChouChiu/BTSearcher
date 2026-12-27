// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/AniBtProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

QString decodeBasicHtmlEntities(QString text) {
    if (!text.contains(QLatin1Char('&'))) {
        return text;
    }
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    return text;
}

QString readNamespacedChild(const pugi::xml_node& parent, const char* fullName, const char* localSuffix) {
    if (const pugi::xml_node direct = parent.child(fullName)) {
        return QString::fromUtf8(direct.child_value()).trimmed();
    }
    const QLatin1String suffix(localSuffix);
    for (const pugi::xml_node child : parent.children()) {
        const QString name = QString::fromUtf8(child.name());
        if (name == suffix || name.endsWith(QLatin1Char(':') + suffix)) {
            return QString::fromUtf8(child.child_value()).trimmed();
        }
    }
    return {};
}

qint64 parsePositiveInt64(const QString& text) {
    bool ok = false;
    const qint64 val = text.trimmed().toLongLong(&ok);
    return (ok && val > 0) ? val : -1;
}

} // namespace

QString AniBtProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AniBtProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AniBtProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AniBtProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool AniBtProvider::requiresAuth() const {
    return false;
}

QUrl AniBtProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/rss/magnets.xml?q=frieren"));
}

QUrl AniBtProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/rss/magnets.xml"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    url.setQuery(q);
    return url;
}

void AniBtProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

void AniBtProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> AniBtProvider::parseRssXml(const QByteArray& xml, const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from AniBT"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse AniBT RSS XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid AniBT RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = decodeBasicHtmlEntities(QString::fromUtf8(itemNode.child_value("title")).trimmed());
        if (title.isEmpty()) {
            continue;
        }

        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString link = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        const QString releasePageUrl =
            provider_utils::resolveUrl(base, readNamespacedChild(itemNode, "anibt:releasePageUrl", "releasePageUrl"));
        const QString detailUrl = !releasePageUrl.isEmpty() ? releasePageUrl : link;

        QString torrentDownloadUrl =
            provider_utils::resolveUrl(base, readNamespacedChild(itemNode, "anibt:torrentUrl", "torrentUrl"));
        qint64 sizeBytes = parsePositiveInt64(readNamespacedChild(itemNode, "anibt:fileSize", "fileSize"));
        QString infoHash;

        if (const pugi::xml_node torrentNode = itemNode.child("torrent")) {
            infoHash = normalizeInfoHash(QString::fromUtf8(torrentNode.child_value("infohash")).trimmed());
            if (sizeBytes < 0) {
                sizeBytes = parsePositiveInt64(QString::fromUtf8(torrentNode.child_value("contentLength")));
            }
        }

        if (const pugi::xml_node enclosure = itemNode.child("enclosure")) {
            const QString encUrl = QString::fromUtf8(enclosure.attribute("url").as_string()).trimmed();
            if (torrentDownloadUrl.isEmpty() && !encUrl.isEmpty()) {
                torrentDownloadUrl = provider_utils::resolveUrl(base, encUrl);
            }
            if (sizeBytes < 0) {
                sizeBytes = parsePositiveInt64(QString::fromUtf8(enclosure.attribute("length").as_string()));
            }
        }

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!guid.isEmpty()) {
            idKey = guid;
        } else if (!detailUrl.isEmpty()) {
            idKey = detailUrl;
        }

        TorrentResult item;
        item.id = QStringLiteral("anibt:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            item.magnetUri = buildMagnetUri(infoHash, title);
        }
        item.category = Category::Anime;
        item.sizeBytes = sizeBytes;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(QString::fromUtf8(itemNode.child_value("pubDate")));

        const QString bgmId = readNamespacedChild(itemNode, "anibt:bgmId", "bgmId");
        if (!bgmId.isEmpty()) {
            item.bangumiId = bgmId;
        }
        const QString animeTitle = readNamespacedChild(itemNode, "anibt:animeTitle", "animeTitle");
        if (!animeTitle.isEmpty()) {
            item.overview = animeTitle;
        }

        for (const pugi::xml_node child : itemNode.children()) {
            const QString name = QString::fromUtf8(child.name());
            if (name == QLatin1String("anibt:customTag") || name.endsWith(QLatin1String(":customTag"))) {
                provider_utils::appendUniqueTag(item.extraTags, QString::fromUtf8(child.child_value()).trimmed());
            }
        }

        const QString groupName = readNamespacedChild(itemNode, "anibt:groupName", "groupName");
        ReleaseMetadataParser::enrich(item);
        if (item.releaseGroup.isEmpty() && !groupName.isEmpty()) {
            item.releaseGroup = groupName;
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

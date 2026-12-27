// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/Bt4gProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <pugixml.hpp>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {

QString Bt4gProvider::id() const {
    return QString::fromLatin1(kId);
}

QString Bt4gProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString Bt4gProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> Bt4gProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool Bt4gProvider::requiresAuth() const {
    return false;
}

QUrl Bt4gProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search?q=ubuntu&page=rss"));
}

QUrl Bt4gProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    q.addQueryItem(QStringLiteral("page"), QStringLiteral("rss"));
    url.setQuery(q);
    return url;
}

void Bt4gProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

void Bt4gProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                  QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (!callback) {
        return;
    }
    TorrentResult updated = item;
    if (updated.magnetUri.isEmpty() && !updated.infoHash.isEmpty()) {
        updated.magnetUri = buildMagnetUri(updated.infoHash, updated.title);
    }
    callback(std::move(updated));
}

std::expected<QList<TorrentResult>, QString> Bt4gProvider::parseRssXml(const QByteArray& xml, const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from BT4G"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse BT4G RSS XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid BT4G RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kSizeRe(R"((?i)([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");

    QList<TorrentResult> results;
    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString link = QString::fromUtf8(itemNode.child_value("link")).trimmed();
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString desc = QString::fromUtf8(itemNode.child_value("description")).trimmed();
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();

        QString magnet;
        QString detailUrl;
        if (link.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
            magnet = link;
        } else {
            detailUrl = provider_utils::resolveUrl(base, link);
        }
        if (magnet.isEmpty()) {
            magnet = provider_utils::extractMagnetFromText(desc);
        }

        QString infoHash = provider_utils::extractInfoHashFromMagnet(magnet);
        if (infoHash.isEmpty()) {
            infoHash = provider_utils::extractHexHashFromText(guid);
        }
        if (magnet.isEmpty() && !infoHash.isEmpty()) {
            magnet = buildMagnetUri(infoHash, title);
        }
        if (magnet.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("bt4g:") + (!infoHash.isEmpty() ? infoHash : title);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.magnetUri = magnet;
        item.infoHash = infoHash;
        item.detailUrl = !detailUrl.isEmpty() ? detailUrl : (base + QStringLiteral("/magnet/") + infoHash);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);
        item.category = Category::Other;

        const QString plainDesc = provider_utils::htmlFragmentToPlainText(desc);
        std::string sizeCap;
        if (RE2::PartialMatch(plainDesc.toStdString(), kSizeRe, &sizeCap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(sizeCap));
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

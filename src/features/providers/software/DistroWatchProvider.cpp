// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/DistroWatchProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

QStringList tokenize(const QString& text) {
    QStringList tokens;
    QString cur;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber()) {
            cur.append(ch);
        } else if (!cur.isEmpty()) {
            tokens.append(cur);
            cur.clear();
        }
    }
    if (!cur.isEmpty()) {
        tokens.append(cur);
    }
    return tokens;
}

} // namespace

QString DistroWatchProvider::id() const {
    return QString::fromLatin1(kId);
}

QString DistroWatchProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString DistroWatchProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> DistroWatchProvider::supportedCategories() const {
    return {Category::Software};
}

QUrl DistroWatchProvider::connectivityCheckUrl(const SiteConfig& config) const {
    return buildFeedUrl(config.effectiveBaseUrl());
}

QUrl DistroWatchProvider::buildFeedUrl(const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    return QUrl(base + QStringLiteral("/news/torrents.xml"));
}

QList<TorrentResult> DistroWatchProvider::filterByQuery(const QList<TorrentResult>& items, const SearchQuery& query) {
    const QStringList tokens = tokenize(query.queryText());
    if (tokens.isEmpty()) {
        return {};
    }

    QList<TorrentResult> matched;
    const int maxResults = query.maxResultsPerProvider;
    for (const TorrentResult& item : items) {
        const QString lowerTitle = item.title.toLower();
        bool allMatch = true;
        for (const QString& token : tokens) {
            if (!lowerTitle.contains(token)) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) {
            matched.append(item);
            if (maxResults > 0 && matched.size() >= maxResults) {
                break;
            }
        }
    }
    return matched;
}

void DistroWatchProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                                 SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildFeedUrl(base);
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("User-Agent", "BTSearcher/1.0 (+https://github.com/chouchiu/BTSearcher)");

    http.get(url, options, context,
             [base, query, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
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
                 cb(filterByQuery(*parsed, query));
             });
}

std::expected<QList<TorrentResult>, QString> DistroWatchProvider::parseRssXml(const QByteArray& xml,
                                                                              const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty RSS response from DistroWatch"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse DistroWatch RSS XML: %1")
                .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid DistroWatch RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString defaultDetail = base + QStringLiteral("/dwres.php?resource=bittorrent");
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        const QString link = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        if (title.isEmpty() || link.isEmpty()) {
            continue;
        }
        if (title.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)) {
            title.chop(8);
        }

        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();

        TorrentResult item;
        item.id = QStringLiteral("distrowatch:") + (!guid.isEmpty() ? guid : link);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = defaultDetail;
        item.torrentDownloadUrl = link;
        item.category = Category::Software;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);

        appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("Linux ISO"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

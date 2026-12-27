// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/AniRipProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <pugixml.hpp>

#include <re2/re2.h>
#include <utility>

namespace btsearcher {
namespace {

bool looksLikeUuid(const QString& text) {
    static const RE2 kUuidRe(R"(^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$)");
    return RE2::FullMatch(text.trimmed().toStdString(), kUuidRe);
}

QString readSizeNodeText(const pugi::xml_node& item) {
    if (const pugi::xml_node n = item.child("anime:size")) {
        return QString::fromUtf8(n.child_value()).trimmed();
    }
    for (const pugi::xml_node child : item.children()) {
        const QString name = QString::fromUtf8(child.name());
        if (name == QLatin1String("size") || name.endsWith(QLatin1String(":size"))) {
            return QString::fromUtf8(child.child_value()).trimmed();
        }
    }
    return {};
}

} // namespace

QString AniRipProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AniRipProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AniRipProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AniRipProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool AniRipProvider::requiresAuth() const {
    return false;
}

QUrl AniRipProvider::buildFeedUrl(const QString& baseUrl) {
    const QString trimmed = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    if (trimmed.isEmpty()) {
        return {};
    }
    QUrl parsed(trimmed);
    if (!parsed.isValid() || parsed.scheme().isEmpty()) {
        return {};
    }
    if (parsed.path().endsWith(QLatin1String(".xml"), Qt::CaseInsensitive)) {
        return parsed;
    }
    return QUrl(trimmed + QStringLiteral("/ani-download.xml"));
}

QUrl AniRipProvider::connectivityCheckUrl(const SiteConfig& config) const {
    return buildFeedUrl(config.effectiveBaseUrl());
}

void AniRipProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString effectiveBase = config.effectiveBaseUrl();
    const QUrl url = buildFeedUrl(effectiveBase);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const int maxResults = query.maxResultsPerProvider;
    const RequestOptions options = provider_utils::buildRequestOptions(config);

    http.get(
        url, options, context,
        [effectiveBase, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
            if (!response) {
                cb(std::unexpected(response.error()));
                return;
            }
            if (!response->isSuccess()) {
                cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                return;
            }

            auto parsed = parseRssXml(response->body, effectiveBase);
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

void AniRipProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> AniRipProvider::parseRssXml(const QByteArray& xml,
                                                                         const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from ANi"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse ANi RSS XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid ANi RSS XML: missing <channel>"));
    }

    const QUrl baseParsed(provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl)));
    const QString origin = baseParsed.isValid() && !baseParsed.scheme().isEmpty()
                               ? QStringLiteral("%1://%2").arg(baseParsed.scheme(), baseParsed.host())
                               : QStringLiteral("https://api.ani.rip");

    QList<TorrentResult> results;
    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString link = provider_utils::resolveUrl(origin, QString::fromUtf8(itemNode.child_value("link")));
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        const QString categoryText = QString::fromUtf8(itemNode.child_value("category")).trimmed();

        QString torrentDownloadUrl;
        QString magnetUri;
        QString infoHash;
        qint64 sizeBytes = -1;
        bool isDirect = false;

        if (const pugi::xml_node enclosure = itemNode.child("enclosure")) {
            const QString encUrl = QString::fromUtf8(enclosure.attribute("url").as_string()).trimmed();
            const QString encType = QString::fromUtf8(enclosure.attribute("type").as_string()).trimmed().toLower();
            if (encUrl.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                magnetUri = encUrl;
                infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri));
            } else if (!encUrl.isEmpty()) {
                torrentDownloadUrl = provider_utils::resolveUrl(origin, encUrl);
                isDirect = !(encType.contains(QLatin1String("bittorrent")) ||
                             torrentDownloadUrl.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive));
            }
            bool lenOk = false;
            const qint64 encLen = QString::fromUtf8(enclosure.attribute("length").as_string()).toLongLong(&lenOk);
            if (lenOk && encLen > 1) {
                sizeBytes = encLen;
            }
        }

        if (torrentDownloadUrl.isEmpty() && magnetUri.isEmpty() && !link.isEmpty()) {
            if (link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                magnetUri = link;
                infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri));
            } else if (link.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                       link.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive)) {
                torrentDownloadUrl = link;
                isDirect = false;
            } else {
                torrentDownloadUrl = link;
                isDirect = true;
            }
        }

        if (sizeBytes < 0) {
            const QString animeSizeText = readSizeNodeText(itemNode);
            if (!animeSizeText.isEmpty()) {
                sizeBytes = ReleaseMetadataParser::parseSizeToBytes(animeSizeText);
            }
        }

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!guid.isEmpty()) {
            idKey = guid;
        } else if (!link.isEmpty()) {
            idKey = link;
        }

        TorrentResult item;
        item.id = QStringLiteral("ani_rip:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = link;
        item.magnetUri = magnetUri;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.infoHash = infoHash;
        item.isDirectDownload = isDirect;
        item.category = Category::Anime;
        item.sizeBytes = sizeBytes;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);

        if (isDirect) {
            provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Direct"));
        }
        if (!categoryText.isEmpty() && !looksLikeUuid(categoryText)) {
            provider_utils::appendUniqueTag(item.extraTags, categoryText);
        }

        ReleaseMetadataParser::enrich(item);
        if (item.releaseGroup.isEmpty()) {
            item.releaseGroup = QStringLiteral("ANi");
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

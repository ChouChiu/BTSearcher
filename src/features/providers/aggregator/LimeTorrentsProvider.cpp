// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/LimeTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <pugixml.hpp>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

Category mapLimeCategory(const QString& catText) {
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
    if (lower.contains(QLatin1String("app")) || lower.contains(QLatin1String("software"))) {
        return Category::Software;
    }
    return Category::Other;
}

} // namespace

QString LimeTorrentsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString LimeTorrentsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString LimeTorrentsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> LimeTorrentsProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool LimeTorrentsProvider::requiresAuth() const {
    return false;
}

QUrl LimeTorrentsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/searchrss/ubuntu/"));
}

QUrl LimeTorrentsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(term));
    return QUrl(base + QStringLiteral("/searchrss/") + encoded + QLatin1Char('/'));
}

void LimeTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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

void LimeTorrentsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> LimeTorrentsProvider::parseRssXml(const QByteArray& xml,
                                                                               const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from LimeTorrents"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse LimeTorrents RSS XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid LimeTorrents RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kSeedsRe(R"((?i)Seeds\s*:\s*(\d+))");
    static const RE2 kLeechersRe(R"((?i)Leechers\s*:?\s*(\d+))");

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
        const QString desc = QString::fromUtf8(itemNode.child_value("description")).trimmed();

        const pugi::xml_node enclosure = itemNode.child("enclosure");
        const QString torrentUrl =
            enclosure ? QString::fromUtf8(enclosure.attribute("url").as_string()).trimmed() : QString();
        const QString infoHash = provider_utils::extractHexHashFromText(torrentUrl);

        if (torrentUrl.isEmpty() && infoHash.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("limetorrents:") + (!infoHash.isEmpty() ? infoHash : detailUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = torrentUrl;
        item.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            item.magnetUri = buildMagnetUri(infoHash, title);
        }
        item.category = mapLimeCategory(categoryText);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);

        bool sizeOk = false;
        const qint64 rawBytes = sizeText.toLongLong(&sizeOk);
        item.sizeBytes = (sizeOk && rawBytes >= 0) ? rawBytes : ReleaseMetadataParser::parseSizeToBytes(sizeText);

        std::string cap;
        if (RE2::PartialMatch(desc.toStdString(), kSeedsRe, &cap)) {
            item.seeders = QString::fromStdString(cap).toInt();
        }
        if (RE2::PartialMatch(desc.toStdString(), kLeechersRe, &cap)) {
            item.leechers = QString::fromStdString(cap).toInt();
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/nyaa/NyaaProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <pugixml.hpp>
#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {
namespace {

QString mapCategoryToNyaaParam(Category category, bool nsfw) {
    if (nsfw) {
        return QStringLiteral("0_0");
    }
    switch (category) {
    case Category::Anime:
        return QStringLiteral("1_0");
    case Category::Music:
        return QStringLiteral("2_0");
    case Category::Books:
    case Category::Comics:
        return QStringLiteral("3_0");
    case Category::Movies:
    case Category::TV:
        return QStringLiteral("4_0");
    case Category::Software:
    case Category::Games:
        return QStringLiteral("6_0");
    case Category::All:
    case Category::Other:
    default:
        return QStringLiteral("0_0");
    }
}

Category mapNyaaCategory(const QString& categoryId, const QString& categoryName) {
    const QString id = categoryId.trimmed();
    if (id.startsWith(QLatin1String("1_"))) {
        return Category::Anime;
    }
    if (id.startsWith(QLatin1String("2_"))) {
        return Category::Music;
    }
    if (id.startsWith(QLatin1String("3_"))) {
        return Category::Books;
    }
    if (id.startsWith(QLatin1String("4_"))) {
        return Category::TV;
    }
    if (id == QLatin1String("6_2")) {
        return Category::Games;
    }
    if (id.startsWith(QLatin1String("6_"))) {
        return Category::Software;
    }

    const QString lower = categoryName.trimmed().toLower();
    if (lower.startsWith(QLatin1String("anime")) || lower.contains(QLatin1String("art - anime"))) {
        return Category::Anime;
    }
    if (lower.startsWith(QLatin1String("audio"))) {
        return Category::Music;
    }
    if (lower.startsWith(QLatin1String("literature")) || lower.contains(QLatin1String("doujinshi")) ||
        lower.contains(QLatin1String("manga"))) {
        return Category::Books;
    }
    if (lower.startsWith(QLatin1String("live action")) || lower.contains(QLatin1String("real life"))) {
        return Category::TV;
    }
    if (lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }
    if (lower.startsWith(QLatin1String("software"))) {
        return Category::Software;
    }

    return Category::Other;
}

int parseIntStrict(const QString& text) {
    bool ok = false;
    const int value = text.trimmed().toInt(&ok);
    return ok ? value : -1;
}

} // namespace

NyaaProvider::NyaaProvider(NyaaSpec spec) : m_spec(std::move(spec)) {}

NyaaSpec NyaaProvider::standardSpec() {
    return NyaaSpec{
        .id = QStringLiteral("nyaa"),
        .displayName = QStringLiteral("Nyaa"),
        .defaultBaseUrl = QStringLiteral("https://nyaa.si"),
        .nsfw = false,
    };
}

NyaaSpec NyaaProvider::sukebeiSpec() {
    return NyaaSpec{
        .id = QStringLiteral("sukebei"),
        .displayName = QStringLiteral("Sukebei Nyaa"),
        .defaultBaseUrl = QStringLiteral("https://sukebei.nyaa.si"),
        .nsfw = true,
    };
}

QString NyaaProvider::id() const {
    return m_spec.id;
}

QString NyaaProvider::displayName() const {
    return m_spec.displayName;
}

QString NyaaProvider::defaultBaseUrl() const {
    return m_spec.defaultBaseUrl;
}

bool NyaaProvider::defaultEnabled() const {
    return !m_spec.nsfw;
}

QList<Category> NyaaProvider::supportedCategories() const {
    return {
        Category::Anime, Category::Books,    Category::Comics, Category::Games,
        Category::Music, Category::Software, Category::Movies, Category::TV,
    };
}

bool NyaaProvider::isNsfw() const {
    return m_spec.nsfw;
}

QUrl NyaaProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/?page=rss"));
}

QUrl NyaaProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl, bool nsfwCategories) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://nyaa.si"));
    QUrl url(base + QStringLiteral("/"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("page"), QStringLiteral("rss"));
    urlQuery.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    urlQuery.addQueryItem(QStringLiteral("c"), mapCategoryToNyaaParam(query.category, nsfwCategories));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> NyaaProvider::parseRssXml(const QByteArray& xml, const QString& baseUrl,
                                                                       const QString& providerId,
                                                                       const QString& providerName) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty RSS response from %1").arg(providerName));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse %1 RSS XML: %2")
                                   .arg(providerName, QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid %1 RSS XML: missing <channel> element")
                .arg(providerName));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://nyaa.si"));
    static const RE2 kViewIdRe(R"(/view/(\d+))");

    QList<TorrentResult> results;
    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString torrentLink = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        const QString guid = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("guid")));
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        const QString seedersText = QString::fromUtf8(itemNode.child_value("nyaa:seeders")).trimmed();
        const QString leechersText = QString::fromUtf8(itemNode.child_value("nyaa:leechers")).trimmed();
        const QString infoHash = QString::fromUtf8(itemNode.child_value("nyaa:infoHash")).trimmed().toLower();
        const QString sizeText = QString::fromUtf8(itemNode.child_value("nyaa:size")).trimmed();
        const QString categoryName = QString::fromUtf8(itemNode.child_value("nyaa:category")).trimmed();
        const QString categoryId = QString::fromUtf8(itemNode.child_value("nyaa:categoryId")).trimmed();

        QString viewId;
        std::string viewCap;
        if (RE2::PartialMatch(guid.toStdString(), kViewIdRe, &viewCap)) {
            viewId = QString::fromStdString(viewCap);
        }

        TorrentResult item;
        QString key = guid;
        if (!viewId.isEmpty()) {
            key = viewId;
        } else if (!infoHash.isEmpty()) {
            key = infoHash;
        }
        item.id = providerId + QLatin1Char(':') + key;
        item.providerId = providerId;
        item.providerName = providerName;
        item.title = title;
        item.detailUrl = guid;
        item.torrentDownloadUrl = torrentLink;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.category = mapNyaaCategory(categoryId, categoryName);
        item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(sizeText);
        item.seeders = parseIntStrict(seedersText);
        item.leechers = parseIntStrict(leechersText);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void NyaaProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                          SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base, m_spec.nsfw);
    const RequestOptions options = provider_utils::buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;
    const QString providerId = m_spec.id;
    const QString providerName = m_spec.displayName;

    http.get(url, options, context,
             [base, maxResults, providerId, providerName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerName, resp)));
                     return;
                 }

                 auto parsed = parseRssXml(resp.body, base, providerId, providerName);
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

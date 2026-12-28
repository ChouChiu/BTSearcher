// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/AcademicTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMutexLocker>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

constexpr qint64 kCacheTtlSecs = 30LL * 60LL;

Category mapAcademicCategory(const QString& catText) {
    const QString lower = catText.trimmed().toLower();
    if (lower.contains(QLatin1String("paper")) || lower.contains(QLatin1String("course")) ||
        lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("textbook"))) {
        return Category::Books;
    }
    return Category::Datasets;
}

QStringList tokenizeQuery(const QString& text) {
    QStringList tokens;
    QString current;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber()) {
            current.append(ch);
        } else if (!current.isEmpty()) {
            tokens.append(current);
            current.clear();
        }
    }
    if (!current.isEmpty()) {
        tokens.append(current);
    }
    return tokens;
}

} // namespace

AcademicTorrentsProvider::AcademicTorrentsProvider() : m_cache(std::make_shared<FeedCache>()) {}

QString AcademicTorrentsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AcademicTorrentsProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AcademicTorrentsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AcademicTorrentsProvider::supportedCategories() const {
    return {Category::Datasets, Category::Books};
}

QUrl AcademicTorrentsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    return buildDatabaseUrl(config.effectiveBaseUrl());
}

QUrl AcademicTorrentsProvider::buildDatabaseUrl(const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    return QUrl(base + QStringLiteral("/database.xml"));
}

QList<TorrentResult> AcademicTorrentsProvider::filterItems(const QList<TorrentResult>& allItems,
                                                           const SearchQuery& query) {
    const QStringList tokens = tokenizeQuery(query.queryText());
    if (tokens.isEmpty()) {
        return {};
    }

    QList<TorrentResult> matched;
    const int maxResults = query.maxResultsPerProvider;

    for (const TorrentResult& item : allItems) {
        if (query.category != Category::All && item.category != query.category) {
            continue;
        }
        const QString haystack =
            (item.title + QLatin1Char(' ') + item.overview + QLatin1Char(' ') + item.extraTags.join(QLatin1Char(' ')))
                .toLower();
        bool allMatch = true;
        for (const QString& token : tokens) {
            if (!haystack.contains(token)) {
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

void AcademicTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                      QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const qint64 nowEpoch = QDateTime::currentSecsSinceEpoch();

    {
        QMutexLocker lock(&m_cache->mutex);
        const auto it = m_cache->byBaseUrl.constFind(base);
        if (it != m_cache->byBaseUrl.cend() && (nowEpoch - it->fetchedEpochSecs) < kCacheTtlSecs) {
            callback(filterItems(it->items, query));
            return;
        }
    }

    const QUrl url = buildDatabaseUrl(base);
    const RequestOptions options = provider_utils::buildRequestOptions(config);
    auto cache = m_cache;

    http.get(url, options, context,
             [base, query, cache = std::move(cache),
              cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseDatabaseXml(response->body, base);
                 if (!parsed) {
                     cb(std::unexpected(parsed.error()));
                     return;
                 }
                 {
                     QMutexLocker lock(&cache->mutex);
                     cache->byBaseUrl.insert(base, CachedFeed{QDateTime::currentSecsSinceEpoch(), *parsed});
                 }
                 cb(filterItems(*parsed, query));
             });
}

std::expected<QList<TorrentResult>, QString> AcademicTorrentsProvider::parseDatabaseXml(const QByteArray& xml,
                                                                                        const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty XML response from Academic Torrents"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse Academic Torrents XML: %1")
                .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid Academic Torrents XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = decodeHtmlEntities(QString::fromUtf8(itemNode.child_value("title")).trimmed());
        const QString infoHash = normalizeInfoHash(QString::fromUtf8(itemNode.child_value("infohash")).trimmed());
        if (title.isEmpty() || infoHash.size() != 40) {
            continue;
        }

        const QString categoryText = QString::fromUtf8(itemNode.child_value("category")).trimmed();
        const QString link = provider_utils::resolveUrl(base, QString::fromUtf8(itemNode.child_value("link")));
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString desc = stripHtmlToPlainText(QString::fromUtf8(itemNode.child_value("description")));
        const QString sizeText = QString::fromUtf8(itemNode.child_value("size")).trimmed();
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();

        TorrentResult item;
        item.id = QStringLiteral("academic_torrents:") + infoHash;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        QString detailUrl = link;
        if (detailUrl.isEmpty()) {
            detailUrl = !guid.isEmpty() ? guid : (base + QStringLiteral("/details/") + infoHash);
        }
        item.detailUrl = std::move(detailUrl);
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.torrentDownloadUrl = base + QStringLiteral("/download/") + infoHash + QStringLiteral(".torrent");
        item.category = mapAcademicCategory(categoryText);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);
        item.overview = desc.left(400);

        bool sizeOk = false;
        const qint64 rawBytes = sizeText.toLongLong(&sizeOk);
        item.sizeBytes = (sizeOk && rawBytes >= 0) ? rawBytes : ReleaseMetadataParser::parseSizeToBytes(sizeText);

        if (!categoryText.isEmpty()) {
            appendUniqueCaseInsensitive(item.extraTags, categoryText);
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

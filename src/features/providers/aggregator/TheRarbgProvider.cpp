// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/TheRarbgProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QTimeZone>

#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

Category mapTheRarbgCategory(const QString& cat) {
    const QString lower = cat.trimmed().toLower();
    if (lower == QLatin1String("anime")) {
        return Category::Anime;
    }
    if (lower == QLatin1String("movies") || lower == QLatin1String("tv") || lower == QLatin1String("documentaries")) {
        return Category::MoviesTV;
    }
    if (lower == QLatin1String("games")) {
        return Category::Games;
    }
    if (lower == QLatin1String("music")) {
        return Category::Music;
    }
    if (lower == QLatin1String("apps") || lower == QLatin1String("software")) {
        return Category::Software;
    }
    if (lower == QLatin1String("books")) {
        return Category::Books;
    }
    return Category::Other;
}

QString slugifyTitle(const QString& title) {
    QString slug;
    slug.reserve(64);
    bool prevDash = false;
    for (const QChar ch : title.toLower()) {
        if ((ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) || (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            slug.append(ch);
            prevDash = false;
        } else if (!slug.isEmpty() && !prevDash) {
            slug.append(QLatin1Char('-'));
            prevDash = true;
        }
        if (slug.size() >= 64) {
            break;
        }
    }
    while (slug.endsWith(QLatin1Char('-'))) {
        slug.chop(1);
    }
    return slug.isEmpty() ? QStringLiteral("torrent") : slug;
}

QString sanitizeKeywordsSegment(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        if (ch == QLatin1Char('/') || ch == QLatin1Char(':') || ch == QLatin1Char('?') || ch == QLatin1Char('#')) {
            out.append(QLatin1Char(' '));
        } else {
            out.append(ch);
        }
    }
    return out.simplified();
}

} // namespace

QString TheRarbgProvider::id() const {
    return QString::fromLatin1(kId);
}

QString TheRarbgProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString TheRarbgProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> TheRarbgProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool TheRarbgProvider::requiresAuth() const {
    return false;
}

QUrl TheRarbgProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/get-posts/keywords:matrix/?format=json"));
}

QString TheRarbgProvider::selectSearchTerm(const SearchQuery& query) {
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        return query.metadata->imdbId.trimmed();
    }
    return sanitizeKeywordsSegment(query.queryText().trimmed());
}

QUrl TheRarbgProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(term));
    return QUrl(base + QStringLiteral("/get-posts/keywords:") + encoded + QStringLiteral("/?format=json"));
}

void TheRarbgProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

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
                 auto parsed = parseSearchJson(response->body, base);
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

void TheRarbgProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> TheRarbgProvider::parseSearchJson(const QByteArray& jsonBytes,
                                                                               const QString& baseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from TheRARBG"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to parse TheRARBG JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid TheRARBG JSON: root is not an object"));
    }

    const auto resultsIt = root.find("results");
    if (resultsIt == root.end() || !resultsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(resultsIt->size()));

    for (const auto& entry : *resultsIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(entry, "n");
        if (title.isEmpty()) {
            continue;
        }

        const QString pk = provider_utils::jsonString(entry, "pk");
        const QString infoHash = normalizeInfoHash(provider_utils::jsonString(entry, "h"));

        QString idKey = title;
        if (!pk.isEmpty()) {
            idKey = pk;
        } else if (!infoHash.isEmpty()) {
            idKey = infoHash;
        }

        TorrentResult item;
        item.id = QStringLiteral("therarbg:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.infoHash = infoHash;
        if (!infoHash.isEmpty()) {
            item.magnetUri = buildMagnetUri(infoHash, title);
        }
        if (!pk.isEmpty()) {
            item.detailUrl =
                base + QStringLiteral("/post-detail/") + pk + QLatin1Char('/') + slugifyTitle(title) + QLatin1Char('/');
        }

        const QString catStr = provider_utils::jsonString(entry, "c");
        item.category = mapTheRarbgCategory(catStr);

        if (const auto sizeIt = entry.find("s"); sizeIt != entry.end()) {
            item.sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
        }
        if (const qint64 seeders = provider_utils::jsonInt64(entry, "se", -1); seeders >= 0) {
            item.seeders = static_cast<int>(seeders);
        }
        if (const qint64 leechers = provider_utils::jsonInt64(entry, "le", -1); leechers >= 0) {
            item.leechers = static_cast<int>(leechers);
        }
        if (const qint64 addedSec = provider_utils::jsonInt64(entry, "a", -1); addedSec > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(addedSec, QTimeZone::UTC);
        }

        const QString imdbId = provider_utils::jsonString(entry, "i");
        if (imdbId.startsWith(QLatin1String("tt"), Qt::CaseInsensitive)) {
            item.imdbId = imdbId.toLower();
        }

        if (const auto tagsIt = entry.find("tg"); tagsIt != entry.end() && tagsIt->is_array()) {
            for (const auto& tag : *tagsIt) {
                if (tag.is_string()) {
                    provider_utils::appendUniqueTag(item.extraTags, QString::fromStdString(tag.get<std::string>()));
                }
            }
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

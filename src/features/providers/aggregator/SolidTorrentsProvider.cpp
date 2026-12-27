// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/SolidTorrentsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrl>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString categoryParamForSolidApi(const SearchQuery& query) {
    switch (query.category) {
    case Category::MoviesTV:
        if (query.metadata.has_value()) {
            if (query.metadata->idType == MetadataIdType::TmdbTv) {
                return QStringLiteral("3");
            }
            if (query.metadata->idType == MetadataIdType::TmdbMovie) {
                return QStringLiteral("2");
            }
        }
        return {};
    case Category::Anime:
        return QStringLiteral("4");
    case Category::Software:
        return QStringLiteral("5");
    case Category::Games:
        return QStringLiteral("6");
    case Category::Music:
        return QStringLiteral("7");
    case Category::Books:
        return QStringLiteral("9");
    case Category::All:
    case Category::Other:
        return {};
    }
    return {};
}

Category mapSolidApiCategory(const json& obj) {
    const auto it = obj.find("category");
    if (it == obj.end() || it->is_null()) {
        return Category::Other;
    }

    int catNum = -1;
    if (it->is_number_integer()) {
        catNum = it->get<int>();
    } else if (it->is_string()) {
        bool ok = false;
        const int parsed = QString::fromStdString(it->get<std::string>()).trimmed().toInt(&ok);
        if (ok) {
            catNum = parsed;
        }
    }

    switch (catNum) {
    case 2:
    case 3:
        return Category::MoviesTV;
    case 4:
        return Category::Anime;
    case 5:
        return Category::Software;
    case 6:
        return Category::Games;
    case 7:
        return Category::Music;
    case 8:
    case 9:
        return Category::Books;
    case 1:
    case 10:
        return Category::Other;
    default:
        break;
    }

    if (it->is_string()) {
        const QString lower = QString::fromStdString(it->get<std::string>()).trimmed().toLower();
        if (lower.contains(QLatin1String("anime"))) {
            return Category::Anime;
        }
        if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("tv")) ||
            lower.contains(QLatin1String("video")) || lower.contains(QLatin1String("film"))) {
            return Category::MoviesTV;
        }
        if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook")) ||
            lower.contains(QLatin1String("comic"))) {
            return Category::Books;
        }
        if (lower.contains(QLatin1String("game"))) {
            return Category::Games;
        }
        if (lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio"))) {
            return Category::Music;
        }
        if (lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app")) ||
            lower.contains(QLatin1String("pc"))) {
            return Category::Software;
        }
    }

    return Category::Other;
}

} // namespace

SolidTorrentsProvider::SolidTorrentsProvider(SolidApiSpec spec) : m_spec(std::move(spec)) {}

SolidApiSpec SolidTorrentsProvider::solidTorrentsSpec() {
    return SolidApiSpec{
        .id = QString::fromLatin1(kId),
        .displayName = QString::fromLatin1(kDisplayName),
        .defaultBaseUrl = QString::fromLatin1(kDefaultBaseUrl),
    };
}

SolidApiSpec SolidTorrentsProvider::bitSearchSpec() {
    return SolidApiSpec{
        .id = QStringLiteral("bitsearch"),
        .displayName = QStringLiteral("BitSearch"),
        .defaultBaseUrl = QStringLiteral("https://bitsearch.to"),
    };
}

QString SolidTorrentsProvider::id() const {
    return m_spec.id;
}

QString SolidTorrentsProvider::displayName() const {
    return m_spec.displayName;
}

QString SolidTorrentsProvider::defaultBaseUrl() const {
    return m_spec.defaultBaseUrl;
}

QList<Category> SolidTorrentsProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool SolidTorrentsProvider::requiresAuth() const {
    return false;
}

QUrl SolidTorrentsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/v1/search?q=ubuntu&sort=seeders"));
}

void SolidTorrentsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                   QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    QUrl url(base + QStringLiteral("/api/v1/search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), term);
    urlQuery.addQueryItem(QStringLiteral("sort"), QStringLiteral("seeders"));
    const QString catParam = categoryParamForSolidApi(query);
    if (!catParam.isEmpty()) {
        urlQuery.addQueryItem(QStringLiteral("category"), catParam);
    }
    url.setQuery(urlQuery);

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    const int maxResults = query.maxResultsPerProvider;
    const QString providerId = m_spec.id;
    const QString providerName = m_spec.displayName;

    http.get(url, options, context,
             [base, maxResults, providerId, providerName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerName, *response)));
                     return;
                 }

                 auto parsed = parseSearchJson(response->body, base, providerId, providerName);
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

void SolidTorrentsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> SolidTorrentsProvider::parseSearchJson(const QByteArray& raw,
                                                                                    const QString& baseUrl,
                                                                                    const QString& providerId,
                                                                                    const QString& providerName) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from %1").arg(providerName));
    }

    const json doc = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return std::unexpected(QStringLiteral("Failed to parse %1 JSON").arg(providerName));
    }

    if (doc.contains("success") && doc["success"].is_boolean() && !doc["success"].get<bool>()) {
        const QString err = provider_utils::jsonString(doc, "error");
        return std::unexpected(err.isEmpty() ? QStringLiteral("%1 returned success=false").arg(providerName) : err);
    }

    if (!doc.contains("results") || !doc["results"].is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(doc["results"].size()));

    for (const auto& obj : doc["results"]) {
        if (!obj.is_object()) {
            continue;
        }

        const QString title = provider_utils::jsonString(obj, "title");
        if (title.isEmpty()) {
            continue;
        }

        const QString entryId = provider_utils::jsonString(obj, "id");
        QString infoHash = provider_utils::jsonString(obj, "infohash").toLower();
        if (infoHash.isEmpty()) {
            infoHash = provider_utils::jsonString(obj, "infoHash").toLower();
        }
        QString magnet = provider_utils::jsonString(obj, "magnet");
        if (infoHash.isEmpty() && !magnet.isEmpty()) {
            infoHash = provider_utils::extractInfoHashFromMagnet(magnet);
        }
        if (magnet.isEmpty() && !infoHash.isEmpty()) {
            magnet = buildMagnetUri(infoHash, title);
        }
        if (magnet.isEmpty() && infoHash.isEmpty()) {
            continue;
        }

        TorrentResult result;
        const QString key = !entryId.isEmpty() ? entryId : infoHash;
        result.id = providerId + QLatin1Char(':') + key;
        result.providerId = providerId;
        result.providerName = providerName;
        result.title = title;
        result.infoHash = infoHash;
        result.magnetUri = magnet;
        if (!entryId.isEmpty()) {
            const QString detailPrefix =
                (providerId == QLatin1String("bitsearch")) ? QStringLiteral("/info/") : QStringLiteral("/torrents/");
            result.detailUrl = base + detailPrefix + entryId;
        }
        result.category = mapSolidApiCategory(obj);

        if (obj.contains("size")) {
            result.sizeBytes = provider_utils::jsonSizeBytes(obj["size"]);
        }

        int seeders = static_cast<int>(provider_utils::jsonInt64(obj, "seeders", -1));
        int leechers = static_cast<int>(provider_utils::jsonInt64(obj, "leechers", -1));
        if ((seeders < 0 || leechers < 0) && obj.contains("swarm") && obj["swarm"].is_object()) {
            if (seeders < 0) {
                seeders = static_cast<int>(provider_utils::jsonInt64(obj["swarm"], "seeders", -1));
            }
            if (leechers < 0) {
                leechers = static_cast<int>(provider_utils::jsonInt64(obj["swarm"], "leechers", -1));
            }
        }
        result.seeders = seeders;
        result.leechers = leechers;

        QString dateStr = provider_utils::jsonString(obj, "createdAt");
        if (dateStr.isEmpty()) {
            dateStr = provider_utils::jsonString(obj, "updatedAt");
        }
        if (dateStr.isEmpty()) {
            dateStr = provider_utils::jsonString(obj, "imported");
        }
        result.uploadTime = provider_utils::parseRfc2822OrIsoUtc(dateStr);

        if (obj.contains("verified") && obj["verified"].is_boolean() && obj["verified"].get<bool>()) {
            provider_utils::appendUniqueTag(result.extraTags, QStringLiteral("Verified"));
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

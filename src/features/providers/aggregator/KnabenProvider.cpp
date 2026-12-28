// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/KnabenProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrl>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

json categoryFilterForKnaben(Category category) {
    switch (category) {
    case Category::Movies:
        return json::array({3000000});
    case Category::TV:
        return json::array({2000000});
    case Category::Books:
    case Category::Comics:
        return json::array({9000000});
    case Category::Audiobooks:
        return json::array({1003000});
    case Category::Games:
        return json::array({4001000, 7000000});
    case Category::Music:
        return json::array({1000000});
    case Category::Software:
        return json::array({4002000, 4003000, 4004000});
    case Category::Anime:
        return json::array({6000000});
    case Category::Datasets:
    case Category::All:
    case Category::Other:
        return json::array();
    }
    return json::array();
}

Category mapSingleKnabenCategoryId(int catId) {
    if (catId >= 6000000 && catId < 7000000) {
        return Category::Anime;
    }
    if (catId >= 3000000 && catId < 4000000) {
        return Category::Movies;
    }
    if (catId >= 2000000 && catId < 3000000) {
        return Category::TV;
    }
    if (catId >= 9000000 && catId < 10000000) {
        return Category::Books;
    }
    if ((catId >= 4001000 && catId < 4002000) || (catId >= 7000000 && catId < 8000000)) {
        return Category::Games;
    }
    if (catId >= 4000000 && catId < 5000000) {
        return Category::Software;
    }
    if (catId == 1003000) {
        return Category::Audiobooks;
    }
    if (catId >= 1000000 && catId < 2000000) {
        return Category::Music;
    }
    if (catId == 5070) {
        return Category::Anime;
    }
    if (catId == 4050 || (catId >= 1000 && catId < 2000)) {
        return Category::Games;
    }
    if (catId >= 7000 && catId < 8000) {
        return Category::Books;
    }
    if (catId >= 2000 && catId < 3000) {
        return Category::Movies;
    }
    if (catId >= 5000 && catId < 6000) {
        return Category::TV;
    }
    if (catId >= 3000 && catId < 4000) {
        return Category::Music;
    }
    if (catId >= 4000 && catId < 5000) {
        return Category::Software;
    }
    return Category::Other;
}

Category mapKnabenCategory(const json& hit, const QString& categoryName) {
    QList<int> ids;
    if (const auto catIt = hit.find("categoryId"); catIt != hit.end() && !catIt->is_null()) {
        if (catIt->is_array()) {
            for (const json& elem : *catIt) {
                const int parsed = jsonInt(elem, -1);
                if (parsed >= 0) {
                    ids.append(parsed);
                }
            }
        } else {
            const int parsed = jsonInt(*catIt, -1);
            if (parsed >= 0) {
                ids.append(parsed);
            }
        }
    }

    Category fallback = Category::Other;
    for (int catId : ids) {
        const Category mapped = mapSingleKnabenCategoryId(catId);
        if (mapped == Category::Anime || mapped == Category::Games || mapped == Category::Books) {
            return mapped;
        }
        if (mapped != Category::Other && fallback == Category::Other) {
            fallback = mapped;
        }
    }
    if (fallback != Category::Other) {
        return fallback;
    }

    const QString lower = categoryName.trimmed().toLower();
    if (lower.isEmpty()) {
        return Category::Other;
    }
    if (lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QLatin1String("audiobook"))) {
        return Category::Audiobooks;
    }
    if (lower.contains(QLatin1String("comic")) || lower.contains(QLatin1String("manga"))) {
        return Category::Comics;
    }
    if (lower.contains(QLatin1String("tv")) || lower.contains(QLatin1String("series"))) {
        return Category::TV;
    }
    if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("film")) ||
        lower.contains(QLatin1String("video"))) {
        return Category::Movies;
    }
    if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("game")) || lower.contains(QLatin1String("console"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio")) ||
        lower.contains(QLatin1String("flac")) || lower.contains(QLatin1String("mp3"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app")) ||
        lower.contains(QLatin1String("pc")) || lower.contains(QLatin1String("mac")) ||
        lower.contains(QLatin1String("linux")) || lower.contains(QLatin1String("unix"))) {
        return Category::Software;
    }
    return Category::Other;
}

} // namespace

QString KnabenProvider::id() const {
    return QString::fromLatin1(kId);
}

QString KnabenProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString KnabenProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> KnabenProvider::supportedCategories() const {
    return {
        Category::All,   Category::Movies, Category::TV,         Category::Anime, Category::Games,
        Category::Books, Category::Comics, Category::Audiobooks, Category::Music, Category::Software,
    };
}

bool KnabenProvider::supportsImdbDirect() const {
    return true;
}

void KnabenProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
    if (!callback) {
        return;
    }

    QString term = query.queryText().trimmed();
    if (term.isEmpty() && query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        term = query.metadata->imdbId.trimmed();
    }
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString baseUrl = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url(baseUrl + QStringLiteral("/v1"));

    const int requestedSize = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 300) : 50;

    json payload = {
        {"search_type", "100%"}, {"search_field", "title"},   {"query", term.toStdString()},
        {"order_by", "seeders"}, {"order_direction", "desc"}, {"from", 0},
        {"size", requestedSize}, {"hide_unsafe", true},
    };

    if (query.category != Category::All) {
        const json cats = categoryFilterForKnaben(query.category);
        if (!cats.empty()) {
            payload["categories"] = cats;
        }
    }

    const std::string dumped = payload.dump();
    const QByteArray jsonBody(dumped.data(), static_cast<qsizetype>(dumped.size()));
    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.postJson(url, jsonBody, provider_utils::buildRequestOptions(config), context,
                  [baseUrl, maxResults, providerDisplayName,
                   cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                      if (!resp) {
                          cb(std::unexpected(resp.error()));
                          return;
                      }
                      if (!resp->isSuccess()) {
                          cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, *resp)));
                          return;
                      }

                      auto parsed = parseSearchJson(resp->body, baseUrl);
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

std::expected<QList<TorrentResult>, QString> KnabenProvider::parseSearchJson(const QByteArray& rawJson,
                                                                             const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty JSON response from Knaben"));
    }

    const json root = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (root.is_discarded()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse Knaben JSON"));
    }
    if (!root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected Knaben JSON payload: expected object"));
    }

    const auto hitsIt = root.find("hits");
    if (hitsIt == root.end() || !hitsIt->is_array()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers",
                                                           "Unexpected Knaben JSON payload: missing 'hits' array"));
    }

    const QString effectiveBase = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));

    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(hitsIt->size()));

    for (const json& hit : *hitsIt) {
        if (!hit.is_object()) {
            continue;
        }

        const QString title = jsonString(hit, "title").trimmed();
        if (title.isEmpty()) {
            continue;
        }

        QString infoHash = jsonString(hit, "hash").trimmed().toLower();
        QString magnetUri = jsonString(hit, "magnetUrl").trimmed();
        const QString link = jsonString(hit, "link").trimmed();
        const QString details = jsonString(hit, "details").trimmed();

        if (magnetUri.isEmpty() && link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            magnetUri = link;
        }
        if (infoHash.isEmpty() && !magnetUri.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUri);
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        QString detailUrl;
        QString torrentDownloadUrl;
        if (!details.isEmpty()) {
            detailUrl = provider_utils::resolveUrl(effectiveBase, details);
        }
        if (!link.isEmpty() && !link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            const QString resolvedLink = provider_utils::resolveUrl(effectiveBase, link);
            if (link.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                link.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive)) {
                torrentDownloadUrl = resolvedLink;
            }
            if (detailUrl.isEmpty()) {
                detailUrl = resolvedLink;
            } else if (torrentDownloadUrl.isEmpty() && resolvedLink != detailUrl) {
                torrentDownloadUrl = resolvedLink;
            }
        }

        qint64 sizeBytes = -1;
        if (const auto bytesIt = hit.find("bytes"); bytesIt != hit.end()) {
            sizeBytes = provider_utils::jsonSizeBytes(*bytesIt);
        }
        if (sizeBytes < 0) {
            if (const auto sizeIt = hit.find("size"); sizeIt != hit.end()) {
                sizeBytes = provider_utils::jsonSizeBytes(*sizeIt);
            }
        }

        const int seeders = jsonInt(hit, "seeders", -1);
        const int leechers = jsonInt(hit, "peers", -1);
        const QDateTime uploadTime = provider_utils::parseRfc2822OrIsoUtc(jsonString(hit, "date"));

        const QString categoryStr = jsonString(hit, "category");
        const Category category = mapKnabenCategory(hit, categoryStr);
        const QString cachedOrigin = jsonString(hit, "cachedOrigin").trimmed();

        TorrentResult result;
        const QString hitId = jsonString(hit, "id").trimmed();
        if (!infoHash.isEmpty()) {
            result.id = QStringLiteral("knaben:") + infoHash;
        } else if (!hitId.isEmpty()) {
            result.id = QStringLiteral("knaben:") + hitId;
        } else if (!detailUrl.isEmpty()) {
            result.id = QStringLiteral("knaben:") + detailUrl;
        } else {
            result.id = QStringLiteral("knaben:") + title;
        }

        result.providerId = QString::fromLatin1(kId);
        result.providerName = cachedOrigin.isEmpty()
                                  ? QString::fromLatin1(kDisplayName)
                                  : QStringLiteral("%1 (%2)").arg(QString::fromLatin1(kDisplayName), cachedOrigin);
        result.title = title;
        result.detailUrl = detailUrl;
        result.magnetUri = magnetUri;
        result.torrentDownloadUrl = torrentDownloadUrl;
        result.infoHash = infoHash;
        result.category = category;
        result.sizeBytes = sizeBytes;
        result.seeders = seeders;
        result.leechers = leechers;
        result.uploadTime = uploadTime;

        if (!cachedOrigin.isEmpty()) {
            appendUniqueCaseInsensitive(result.extraTags, cachedOrigin);
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

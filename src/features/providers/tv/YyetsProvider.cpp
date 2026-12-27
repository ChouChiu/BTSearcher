// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/YyetsProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <memory>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

Category mapYyetsChannel(const QString& channel) {
    const QString lower = channel.trimmed().toLower();
    if (lower == QLatin1String("anime")) {
        return Category::Anime;
    }
    return Category::MoviesTV;
}

} // namespace

QString YyetsProvider::id() const {
    return QString::fromLatin1(kId);
}

QString YyetsProvider::displayName() const {
    return QString::fromUtf8(kDisplayName);
}

QString YyetsProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> YyetsProvider::supportedCategories() const {
    return {Category::All, Category::MoviesTV, Category::Anime};
}

bool YyetsProvider::requiresAuth() const {
    return false;
}

QUrl YyetsProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/resource?keyword=matrix"));
}

QUrl YyetsProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/resource"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("keyword"), term);
    url.setQuery(q);
    return url;
}

QUrl YyetsProvider::buildDetailApiUrl(const QString& resourceId, const QString& baseUrl) {
    const QString trimmed = resourceId.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/resource"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("id"), trimmed);
    url.setQuery(q);
    return url;
}

void YyetsProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

    auto sharedCb = std::make_shared<SearchCallback>(std::move(callback));

    http.get(url, options, context,
             [base, maxResults, options, &http, context, sharedCb](std::expected<HttpResponse, QString> response) {
                 if (!response) {
                     (*sharedCb)(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     (*sharedCb)(
                         std::unexpected(provider_utils::formatHttpError(QString::fromUtf8(kDisplayName), *response)));
                     return;
                 }
                 auto ids = parseSearchResourceIds(response->body, 3);
                 if (!ids) {
                     (*sharedCb)(std::unexpected(ids.error()));
                     return;
                 }
                 if (ids->isEmpty()) {
                     (*sharedCb)(QList<TorrentResult>{});
                     return;
                 }

                 struct BatchState {
                     int remaining = 0;
                     QList<TorrentResult> combined;
                 };
                 auto state = std::make_shared<BatchState>();
                 state->remaining = static_cast<int>(ids->size());

                 for (const QString& resId : *ids) {
                     const QUrl detailUrl = buildDetailApiUrl(resId, base);
                     http.get(detailUrl, options, context,
                              [base, maxResults, state, sharedCb](std::expected<HttpResponse, QString> detailResp) {
                                  if (detailResp && detailResp->isSuccess()) {
                                      if (auto parsed = parseResourceDetailJson(detailResp->body, base);
                                          parsed.has_value()) {
                                          state->combined.append(*parsed);
                                      }
                                  }
                                  --state->remaining;
                                  if (state->remaining <= 0) {
                                      if (maxResults > 0 && state->combined.size() > maxResults) {
                                          state->combined.resize(maxResults);
                                      }
                                      (*sharedCb)(std::move(state->combined));
                                  }
                              });
                 }
             });
}

void YyetsProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QStringList, QString> YyetsProvider::parseSearchResourceIds(const QByteArray& jsonBytes,
                                                                          int maxResources) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from YYeTs"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to parse YYeTs JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid YYeTs JSON: root is not an object"));
    }

    const auto resIt = root.find("resource");
    if (resIt == root.end() || !resIt->is_array()) {
        return QStringList{};
    }

    QStringList ids;
    for (const auto& entry : *resIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString idStr = provider_utils::jsonString(entry, "id");
        if (!idStr.isEmpty() && !ids.contains(idStr)) {
            ids.append(idStr);
            if (maxResources > 0 && ids.size() >= maxResources) {
                break;
            }
        }
    }
    return ids;
}

std::expected<QList<TorrentResult>, QString> YyetsProvider::parseResourceDetailJson(const QByteArray& jsonBytes,
                                                                                    const QString& baseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty detail JSON response from YYeTs"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(
            QStringLiteral("Failed to parse YYeTs detail JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_object()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QString resId;
    QString cnName;
    QString enName;
    Category category = Category::MoviesTV;

    if (const auto infoIt = dataIt->find("info"); infoIt != dataIt->end() && infoIt->is_object()) {
        resId = provider_utils::jsonString(*infoIt, "id");
        cnName = provider_utils::jsonString(*infoIt, "cnname");
        enName = provider_utils::jsonString(*infoIt, "enname");
        category = mapYyetsChannel(provider_utils::jsonString(*infoIt, "channel"));
    }

    const QString detailPageUrl = !resId.isEmpty() ? (base + QStringLiteral("/resource?id=") + resId) : base;

    const auto listIt = dataIt->find("list");
    if (listIt == dataIt->end() || !listIt->is_array()) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    for (const auto& season : *listIt) {
        if (!season.is_object()) {
            continue;
        }
        const auto itemsIt = season.find("items");
        if (itemsIt == season.end() || !itemsIt->is_object()) {
            continue;
        }

        for (auto fmtIt = itemsIt->begin(); fmtIt != itemsIt->end(); ++fmtIt) {
            if (!fmtIt.value().is_array()) {
                continue;
            }
            const QString fmtTag = QString::fromStdString(fmtIt.key()).trimmed();
            for (const auto& fileEntry : fmtIt.value()) {
                if (!fileEntry.is_object()) {
                    continue;
                }
                const auto filesIt = fileEntry.find("files");
                if (filesIt == fileEntry.end() || !filesIt->is_array()) {
                    continue;
                }

                QString magnetUri;
                for (const auto& linkObj : *filesIt) {
                    if (!linkObj.is_object()) {
                        continue;
                    }
                    const QString addr = provider_utils::jsonString(linkObj, "address");
                    if (addr.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                        magnetUri = addr;
                        break;
                    }
                }
                if (magnetUri.isEmpty()) {
                    continue;
                }

                QString title = provider_utils::jsonString(fileEntry, "name");
                if (title.isEmpty()) {
                    title = !cnName.isEmpty() ? cnName : enName;
                }
                if (title.isEmpty()) {
                    continue;
                }

                const QString itemId = provider_utils::jsonString(fileEntry, "itemid");
                const QString infoHash = normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri));

                QString idKey = title;
                if (!infoHash.isEmpty()) {
                    idKey = infoHash;
                } else if (!itemId.isEmpty()) {
                    idKey = itemId;
                }

                TorrentResult item;
                item.id = QStringLiteral("yyets:") + idKey;
                item.providerId = QString::fromLatin1(kId);
                item.providerName = QString::fromUtf8(kDisplayName);
                item.title = title;
                item.detailUrl = detailPageUrl;
                item.magnetUri = magnetUri;
                item.infoHash = infoHash;
                item.category = category;
                item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(provider_utils::jsonString(fileEntry, "size"));

                const qint64 dateline = provider_utils::jsonInt64(fileEntry, "dateline", -1);
                if (dateline > 0) {
                    item.uploadTime = QDateTime::fromSecsSinceEpoch(dateline, QTimeZone::UTC);
                }

                if (!cnName.isEmpty() && !enName.isEmpty()) {
                    item.overview = QStringLiteral("%1 / %2").arg(cnName, enName);
                } else if (!cnName.isEmpty()) {
                    item.overview = cnName;
                }

                provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("YYeTs"));
                if (!fmtTag.isEmpty()) {
                    provider_utils::appendUniqueTag(item.extraTags, fmtTag);
                }

                ReleaseMetadataParser::enrich(item);
                if (item.releaseGroup.isEmpty()) {
                    item.releaseGroup = QStringLiteral("YYeTs");
                }
                results.append(std::move(item));
            }
        }
    }

    return results;
}

} // namespace btsearcher

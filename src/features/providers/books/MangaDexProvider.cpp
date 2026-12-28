// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/MangaDexProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

QString pickLocalizedText(const nlohmann::json& obj) {
    if (!obj.is_object()) {
        return {};
    }
    for (const char* key : {"en", "zh", "zh-hk", "ja-ro", "ja"}) {
        if (const QString val = provider_utils::jsonString(obj, key); !val.isEmpty()) {
            return val;
        }
    }
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().is_string()) {
            const QString val = jsonString(it.value()).trimmed();
            if (!val.isEmpty()) {
                return val;
            }
        }
    }
    return {};
}

} // namespace

QString MangaDexProvider::id() const {
    return QString::fromLatin1(kId);
}

QString MangaDexProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString MangaDexProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> MangaDexProvider::supportedCategories() const {
    return {Category::Comics, Category::Anime};
}

QUrl MangaDexProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/manga?limit=1"));
}

QUrl MangaDexProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/manga"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("title"), query.queryText().trimmed());
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;
    uq.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    uq.addQueryItem(QStringLiteral("includes[]"), QStringLiteral("cover_art"));
    url.setQuery(uq);
    return url;
}

void MangaDexProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                              SearchCallback callback) {
    if (!callback) {
        return;
    }
    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("User-Agent", "BTSearcher/1.0 (+https://github.com/chouchiu/BTSearcher)");
    options.headers.insert("Accept", "application/json");

    http.get(url, options, context, [cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
        if (!response) {
            cb(std::unexpected(response.error()));
            return;
        }
        if (!response->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
            return;
        }
        cb(parseSearchJson(response->body));
    });
}

std::expected<QList<TorrentResult>, QString> MangaDexProvider::parseSearchJson(const QByteArray& body) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from MangaDex"));
    }

    const auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_array()) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    for (const auto& entry : *dataIt) {
        if (!entry.is_object()) {
            continue;
        }
        const QString mangaId = provider_utils::jsonString(entry, "id");
        const auto attrIt = entry.find("attributes");
        if (mangaId.isEmpty() || attrIt == entry.end() || !attrIt->is_object()) {
            continue;
        }

        const QString title = pickLocalizedText(attrIt->contains("title") ? (*attrIt)["title"] : nlohmann::json{});
        if (title.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("mangadex:") + mangaId;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = QStringLiteral("https://mangadex.org/title/") + mangaId;
        item.category = Category::Comics;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(*attrIt, "updatedAt"));
        if (attrIt->contains("description")) {
            item.overview = pickLocalizedText((*attrIt)["description"]).left(400);
        }

        if (const auto relIt = entry.find("relationships"); relIt != entry.end() && relIt->is_array()) {
            for (const auto& rel : *relIt) {
                if (rel.is_object() && provider_utils::jsonString(rel, "type") == QLatin1String("cover_art") &&
                    rel.contains("attributes") && rel["attributes"].is_object()) {
                    const QString fileName = provider_utils::jsonString(rel["attributes"], "fileName");
                    if (!fileName.isEmpty()) {
                        item.posterUrl =
                            QStringLiteral("https://uploads.mangadex.org/covers/%1/%2.256.jpg").arg(mangaId, fileName);
                        break;
                    }
                }
            }
        }

        if (const QString status = provider_utils::jsonString(*attrIt, "status"); !status.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, status);
        }
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Manga"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

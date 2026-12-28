// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/FlathubProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <utility>

namespace btsearcher {

QString FlathubProvider::id() const {
    return QString::fromLatin1(kId);
}

QString FlathubProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString FlathubProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> FlathubProvider::supportedCategories() const {
    return {Category::Software, Category::Games};
}

QUrl FlathubProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/v2/status"));
}

void FlathubProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                             SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url(base + QStringLiteral("/api/v2/search"));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 25;

    nlohmann::json payload = {
        {"query", term.toStdString()},
        {"hits_per_page", limit},
    };
    const QByteArray body = QByteArray::fromStdString(payload.dump());

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    http.postJson(
        url, body, options, context,
        [base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
            if (!response) {
                cb(std::unexpected(response.error()));
                return;
            }
            if (!response->isSuccess()) {
                cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                return;
            }
            cb(parseSearchJson(response->body, base));
        });
}

std::expected<QList<TorrentResult>, QString> FlathubProvider::parseSearchJson(const QByteArray& body,
                                                                              const QString& baseUrl) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from Flathub"));
    }

    const auto hitsIt = root.find("hits");
    if (hitsIt == root.end() || !hitsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const auto& hit : *hitsIt) {
        if (!hit.is_object()) {
            continue;
        }
        const QString appId = provider_utils::jsonString(hit, "app_id");
        const QString name = provider_utils::jsonString(hit, "name");
        if (appId.isEmpty() || name.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("flathub:") + appId;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = name;
        item.detailUrl = base + QStringLiteral("/apps/") + appId;
        item.torrentDownloadUrl = QStringLiteral("https://dl.flathub.org/repo/appstream/%1.flatpakref").arg(appId);
        item.posterUrl = provider_utils::jsonString(hit, "icon");
        item.overview = provider_utils::jsonString(hit, "summary").left(400);
        item.category = Category::Software;
        if (const auto catIt = hit.find("main_categories"); catIt != hit.end() && catIt->is_array()) {
            for (const auto& c : *catIt) {
                if (jsonString(c).compare(QLatin1String("Game"), Qt::CaseInsensitive) == 0) {
                    item.category = Category::Games;
                    break;
                }
            }
        }
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Flatpak"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

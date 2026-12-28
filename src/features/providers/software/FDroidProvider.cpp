// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/FDroidProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrlQuery>

#include <nlohmann/json.hpp>

#include <utility>

namespace btsearcher {

QString FDroidProvider::id() const {
    return QString::fromLatin1(kId);
}

QString FDroidProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString FDroidProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> FDroidProvider::supportedCategories() const {
    return {Category::Software};
}

QUrl FDroidProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/search_apps?q=browser"));
}

QUrl FDroidProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/search_apps"));
    QUrlQuery uq;
    uq.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    url.setQuery(uq);
    return url;
}

void FDroidProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    const RequestOptions options = provider_utils::buildRequestOptions(config);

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

std::expected<QList<TorrentResult>, QString> FDroidProvider::parseSearchJson(const QByteArray& body) {
    const nlohmann::json root = nlohmann::json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid JSON response from F-Droid"));
    }

    const auto appsIt = root.find("apps");
    if (appsIt == root.end() || !appsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    QList<TorrentResult> results;
    for (const auto& app : *appsIt) {
        if (!app.is_object()) {
            continue;
        }
        const QString name = provider_utils::jsonString(app, "name");
        const QString url = provider_utils::jsonString(app, "url");
        if (name.isEmpty() || url.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("fdroid:") + url;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = name;
        item.detailUrl = url;
        item.posterUrl = provider_utils::jsonString(app, "icon");
        item.overview = provider_utils::jsonString(app, "summary").left(400);
        item.category = Category::Software;
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Android FOSS"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

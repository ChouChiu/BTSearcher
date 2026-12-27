// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/music/CcMixterProvider.h"

#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

} // namespace

QString CcMixterProvider::id() const {
    return QString::fromLatin1(kId);
}

QString CcMixterProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString CcMixterProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> CcMixterProvider::supportedCategories() const {
    return {Category::All, Category::Music};
}

bool CcMixterProvider::requiresAuth() const {
    return false;
}

QUrl CcMixterProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/query?tags=piano&limit=1&f=json"));
}

QUrl CcMixterProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/query"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("search"), term);
    q.addQueryItem(QStringLiteral("limit"), QString::number(std::clamp(query.maxResultsPerProvider, 1, 30)));
    q.addQueryItem(QStringLiteral("f"), QStringLiteral("json"));
    url.setQuery(q);
    return url;
}

void CcMixterProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                              SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json, */*");

    http.get(url, options, context, [base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
        if (!res.has_value()) {
            cb(std::unexpected(QStringLiteral("ccMixter request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseTracksJson(res->body, base));
    });
}

void CcMixterProvider::resolveDetails(const TorrentResult& item, const SiteConfig&, HttpClient&, QObject*,
                                      DetailCallback callback) {
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> CcMixterProvider::parseTracksJson(const QByteArray& raw,
                                                                               const QString& baseUrl) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from ccMixter"));
    }

    const json root = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (root.is_discarded() || !root.is_array()) {
        return std::unexpected(QStringLiteral("Failed to parse ccMixter JSON"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(root.size()));

    for (const auto& entry : root) {
        if (!entry.is_object()) {
            continue;
        }
        const QString uploadId = provider_utils::jsonString(entry, "upload_id");
        const QString name = provider_utils::jsonString(entry, "upload_name");
        if (name.isEmpty()) {
            continue;
        }

        const QString artist = provider_utils::jsonString(entry, "user_real_name");
        const QString pageUrl = provider_utils::jsonString(entry, "file_page_url");
        const QString license = provider_utils::jsonString(entry, "license_name");
        const QString desc = provider_utils::jsonString(entry, "upload_description_plain");

        QString downloadUrl;
        qint64 fileSize = -1;
        QString formatExt;
        if (const auto filesIt = entry.find("files"); filesIt != entry.end() && filesIt->is_array()) {
            for (const auto& f : *filesIt) {
                if (!f.is_object()) {
                    continue;
                }
                const QString dl = provider_utils::jsonString(f, "download_url");
                if (!dl.isEmpty()) {
                    downloadUrl = dl;
                    fileSize = provider_utils::jsonInt64(f, "file_rawsize", -1);
                    if (fileSize < 0) {
                        if (const auto szIt = f.find("file_filesize"); szIt != f.end()) {
                            fileSize = provider_utils::jsonSizeBytes(*szIt);
                        }
                    }
                    formatExt = provider_utils::jsonString(f, "file_nicname");
                    break;
                }
            }
        }

        TorrentResult item;
        item.id = QStringLiteral("ccmixter:") + (!uploadId.isEmpty() ? uploadId : name);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = artist.isEmpty() ? name : QStringLiteral("%1 - %2").arg(artist, name);
        item.detailUrl = provider_utils::resolveUrl(base, pageUrl);
        item.torrentDownloadUrl = downloadUrl;
        item.isDirectDownload = true;
        item.category = Category::Music;
        item.sizeBytes = fileSize;
        item.overview = desc.left(400);

        if (!license.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, license);
        }
        if (!formatExt.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, formatExt.toUpper());
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

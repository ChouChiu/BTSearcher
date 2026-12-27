// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/SubsPleaseProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

qint64 extractXlBytesFromMagnet(const QString& magnet) {
    static const RE2 kXlRe(R"((?i)[?&]xl=(\d+))");
    std::string cap;
    if (!RE2::PartialMatch(magnet.toStdString(), kXlRe, &cap)) {
        return -1;
    }
    bool ok = false;
    const qint64 bytes = QString::fromStdString(cap).toLongLong(&ok);
    return (ok && bytes > 0) ? bytes : -1;
}

} // namespace

QString SubsPleaseProvider::id() const {
    return QString::fromLatin1(kId);
}

QString SubsPleaseProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString SubsPleaseProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> SubsPleaseProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool SubsPleaseProvider::requiresAuth() const {
    return false;
}

QUrl SubsPleaseProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/?f=search&tz=UTC&s=frieren"));
}

QUrl SubsPleaseProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("f"), QStringLiteral("search"));
    q.addQueryItem(QStringLiteral("tz"), QStringLiteral("UTC"));
    q.addQueryItem(QStringLiteral("s"), term);
    url.setQuery(q);
    return url;
}

void SubsPleaseProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

void SubsPleaseProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                        QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> SubsPleaseProvider::parseSearchJson(const QByteArray& raw,
                                                                                 const QString& baseUrl) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from SubsPlease"));
    }

    const json doc = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(QStringLiteral("Failed to parse SubsPlease JSON"));
    }
    // SubsPlease returns an empty JSON array `[]` when no results match.
    if (doc.is_array()) {
        return QList<TorrentResult>{};
    }
    if (!doc.is_object()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from SubsPlease"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (!it.value().is_object()) {
            continue;
        }
        const json& entry = it.value();
        const QString show = provider_utils::jsonString(entry, "show");
        const QString episode = provider_utils::jsonString(entry, "episode");
        const QString page = provider_utils::jsonString(entry, "page");
        const QDateTime releaseDate =
            provider_utils::parseRfc2822OrIsoUtc(provider_utils::jsonString(entry, "release_date"));
        const QString entryKey = QString::fromStdString(it.key()).trimmed();

        if (!entry.contains("downloads") || !entry["downloads"].is_array()) {
            continue;
        }

        for (const auto& dl : entry["downloads"]) {
            if (!dl.is_object()) {
                continue;
            }
            const QString magnet = provider_utils::jsonString(dl, "magnet");
            const QString res = provider_utils::jsonString(dl, "res");
            const QString torrentUrl = provider_utils::jsonString(dl, "torrent");
            if (magnet.isEmpty() && torrentUrl.isEmpty()) {
                continue;
            }

            const QString infoHash = provider_utils::extractInfoHashFromMagnet(magnet);
            const QString resSuffix = res.isEmpty() ? QString() : QStringLiteral(" (%1p)").arg(res);
            QString baseName = entryKey;
            if (!show.isEmpty()) {
                baseName = episode.isEmpty() ? show : QStringLiteral("%1 - %2").arg(show, episode);
            }
            const QString title = QStringLiteral("[SubsPlease] %1%2").arg(baseName, resSuffix);

            TorrentResult item;
            item.id =
                QStringLiteral("subsplease:") + (!infoHash.isEmpty() ? infoHash : (entryKey + QLatin1Char(':') + res));
            item.providerId = QString::fromLatin1(kId);
            item.providerName = QString::fromLatin1(kDisplayName);
            item.title = title;
            item.releaseGroup = QStringLiteral("SubsPlease");
            item.magnetUri = magnet;
            item.infoHash = infoHash;
            item.torrentDownloadUrl = torrentUrl;
            if (!page.isEmpty()) {
                item.detailUrl = base + QStringLiteral("/shows/") + page + QLatin1Char('/');
            }
            item.sizeBytes = extractXlBytesFromMagnet(magnet);
            item.uploadTime = releaseDate;
            item.category = Category::Anime;

            ReleaseMetadataParser::enrich(item);
            results.append(std::move(item));
        }
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/TorrentioProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <nlohmann/json.hpp>
#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString extractImdbId(const SearchQuery& query) {
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        return query.metadata->imdbId.trimmed().toLower();
    }
    static const RE2 kImdbRe(R"((?i)^(tt\d{7,10})$)");
    std::string cap;
    if (RE2::FullMatch(query.rawQuery.trimmed().toStdString(), kImdbRe, &cap)) {
        return QString::fromStdString(cap).toLower();
    }
    return {};
}

} // namespace

QString TorrentioProvider::id() const {
    return QString::fromLatin1(kId);
}

QString TorrentioProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString TorrentioProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> TorrentioProvider::supportedCategories() const {
    return {Category::All, Category::MoviesTV, Category::Anime};
}

bool TorrentioProvider::requiresAuth() const {
    return false;
}

bool TorrentioProvider::supportsImdbDirect() const {
    return true;
}

QUrl TorrentioProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/stream/movie/tt0133093.json"));
}

QUrl TorrentioProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString imdbId = extractImdbId(query);
    if (imdbId.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const bool isSeries = query.metadata.has_value() && query.metadata->idType == MetadataIdType::TmdbTv;
    if (isSeries) {
        return QUrl(base + QStringLiteral("/stream/series/") + imdbId + QStringLiteral(":1:1.json"));
    }
    return QUrl(base + QStringLiteral("/stream/movie/") + imdbId + QStringLiteral(".json"));
}

void TorrentioProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QString imdbId = extractImdbId(query);
    const QUrl url = buildSearchUrl(query, config.effectiveBaseUrl());
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json, */*");

    http.get(url, options, context,
             [imdbId, cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
                 if (!res.has_value()) {
                     cb(std::unexpected(QStringLiteral("Torrentio request failed: %1").arg(res.error())));
                     return;
                 }
                 if (!res->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
                     return;
                 }
                 cb(parseStreamsJson(res->body, imdbId));
             });
}

void TorrentioProvider::resolveDetails(const TorrentResult& item, const SiteConfig&, HttpClient&, QObject*,
                                       DetailCallback callback) {
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> TorrentioProvider::parseStreamsJson(const QByteArray& raw,
                                                                                 const QString& imdbId) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from Torrentio"));
    }
    const json root = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected(QStringLiteral("Failed to parse Torrentio JSON"));
    }
    const auto it = root.find("streams");
    if (it == root.end() || !it->is_array()) {
        return QList<TorrentResult>{};
    }

    static const RE2 kSeedersRe(R"(\x{1F464}\s*(\d+))");
    static const RE2 kSizeRe(R"(\x{1F4BE}\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kTrackerRe(R"(\x{2699}\x{FE0F}?\s*([^\r\n]+))");

    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(it->size()));

    for (const auto& stream : *it) {
        if (!stream.is_object()) {
            continue;
        }
        const QString hash = normalizeInfoHash(provider_utils::jsonString(stream, "infoHash"));
        const QString rawTitle = provider_utils::jsonString(stream, "title");
        if (hash.isEmpty() || rawTitle.isEmpty()) {
            continue;
        }

        const QStringList lines = rawTitle.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const QString title = lines.isEmpty() ? rawTitle.trimmed() : lines.first().trimmed();
        const std::string utf8 = rawTitle.toStdString();

        TorrentResult item;
        item.id = QStringLiteral("torrentio:") + hash;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.infoHash = hash;
        item.imdbId = imdbId;
        item.category = Category::MoviesTV;

        QStringList trackers;
        if (const auto srcIt = stream.find("sources"); srcIt != stream.end() && srcIt->is_array()) {
            for (const auto& src : *srcIt) {
                if (!src.is_string()) {
                    continue;
                }
                const QString s = QString::fromStdString(src.get<std::string>()).trimmed();
                if (s.startsWith(QLatin1String("tracker:"))) {
                    trackers.append(s.mid(8));
                    if (trackers.size() >= 8) {
                        break;
                    }
                }
            }
        }
        item.magnetUri = buildMagnetUri(hash, title, trackers);

        std::string cap;
        if (RE2::PartialMatch(utf8, kSeedersRe, &cap)) {
            item.seeders = std::stoi(cap);
        }
        if (RE2::PartialMatch(utf8, kSizeRe, &cap)) {
            item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(cap));
        }
        if (RE2::PartialMatch(utf8, kTrackerRe, &cap)) {
            provider_utils::appendUniqueTag(item.extraTags, QString::fromStdString(cap).trimmed());
        }

        if (!imdbId.isEmpty()) {
            item.detailUrl = QStringLiteral("https://www.imdb.com/title/") + imdbId + QLatin1Char('/');
        }
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

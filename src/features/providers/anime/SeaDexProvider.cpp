// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/SeaDexProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

bool hasAsciiAlnum(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
            (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            ++count;
        }
    }
    return count >= 2;
}

QString escapeFilterValue(QString value) {
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return value;
}

void parseTorrentRecord(const nlohmann::json& rec, const QString& base, const QString& anilistId,
                        QList<TorrentResult>& out) {
    if (!rec.is_object()) {
        return;
    }

    const QString infoHash = normalizeInfoHash(provider_utils::jsonString(rec, "infoHash"));
    if (infoHash.size() != 40) {
        return;
    }

    const QString recId = provider_utils::jsonString(rec, "id");
    const QString releaseGroup = provider_utils::jsonString(rec, "releaseGroup");
    const QString tracker = provider_utils::jsonString(rec, "tracker");
    const QString rawUrl = provider_utils::jsonString(rec, "url");

    qint64 totalBytes = 0;
    QString firstFileName;
    int fileCount = 0;
    if (const auto filesIt = rec.find("files"); filesIt != rec.end() && filesIt->is_array()) {
        fileCount = static_cast<int>(filesIt->size());
        for (const auto& f : *filesIt) {
            if (!f.is_object()) {
                continue;
            }
            if (firstFileName.isEmpty()) {
                firstFileName = provider_utils::jsonString(f, "name");
            }
            const qint64 len = provider_utils::jsonInt64(f, "length", 0);
            if (len > 0) {
                totalBytes += len;
            }
        }
    }

    QString title = firstFileName;
    if (title.isEmpty()) {
        title = !releaseGroup.isEmpty() ? QStringLiteral("[%1] SeaDex Release").arg(releaseGroup)
                                        : QStringLiteral("SeaDex Release %1").arg(infoHash.left(8));
    } else if (fileCount > 1 && !title.contains(QLatin1String("Batch"), Qt::CaseInsensitive)) {
        title += QStringLiteral(" [Batch %1 files]").arg(fileCount);
    }

    QString detailUrl;
    if (rawUrl.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        rawUrl.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        detailUrl = rawUrl;
    } else if (!anilistId.isEmpty()) {
        detailUrl = base + QStringLiteral("/") + anilistId;
    } else {
        detailUrl = base;
    }

    TorrentResult item;
    item.id = QStringLiteral("seadex:") + (!recId.isEmpty() ? recId : infoHash);
    item.providerId = QString::fromLatin1(SeaDexProvider::kId);
    item.providerName = QString::fromLatin1(SeaDexProvider::kDisplayName);
    item.title = title;
    item.detailUrl = std::move(detailUrl);
    item.infoHash = infoHash;
    item.magnetUri = buildMagnetUri(infoHash, title);
    item.category = Category::Anime;
    item.sizeBytes = totalBytes > 0 ? totalBytes : -1;
    item.anilistId = anilistId;

    QString updated = provider_utils::jsonString(rec, "updated");
    if (updated.isEmpty()) {
        updated = provider_utils::jsonString(rec, "created");
    }
    updated.replace(QLatin1Char(' '), QLatin1Char('T'));
    item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(updated);

    if (const auto bestIt = rec.find("isBest"); bestIt != rec.end() && bestIt->is_boolean() && bestIt->get<bool>()) {
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("SeaDex Best"));
    }
    if (const auto dualIt = rec.find("dualAudio"); dualIt != rec.end() && dualIt->is_boolean() && dualIt->get<bool>()) {
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Dual Audio"));
    }
    if (!tracker.isEmpty()) {
        provider_utils::appendUniqueTag(item.extraTags, tracker);
    }

    ReleaseMetadataParser::enrich(item);
    if (item.releaseGroup.isEmpty() && !releaseGroup.isEmpty()) {
        item.releaseGroup = releaseGroup;
    }
    out.append(std::move(item));
}

} // namespace

QString SeaDexProvider::id() const {
    return QString::fromLatin1(kId);
}

QString SeaDexProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString SeaDexProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> SeaDexProvider::supportedCategories() const {
    return {Category::All, Category::Anime};
}

bool SeaDexProvider::requiresAuth() const {
    return false;
}

QUrl SeaDexProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/collections/torrents/records?perPage=3&filter=(tracker='Nyaa')"));
}

QString SeaDexProvider::selectSearchTerm(const SearchQuery& query) {
    QString primary = query.queryText().trimmed();
    if (hasAsciiAlnum(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            if (hasAsciiAlnum(trimmed)) {
                return trimmed;
            }
        }
        QString orig = query.metadata->originalTitle.trimmed();
        if (hasAsciiAlnum(orig)) {
            return orig;
        }
    }
    return {};
}

QUrl SeaDexProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const int limit = query.maxResultsPerProvider > 0 ? std::clamp(query.maxResultsPerProvider, 1, 50) : 30;

    if (query.metadata.has_value() && !query.metadata->anilistId.trimmed().isEmpty()) {
        bool ok = false;
        const qint64 alId = query.metadata->anilistId.trimmed().toLongLong(&ok);
        if (ok && alId > 0) {
            QUrl url(base + QStringLiteral("/api/collections/entries/records"));
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("perPage"), QStringLiteral("5"));
            q.addQueryItem(QStringLiteral("expand"), QStringLiteral("trs"));
            q.addQueryItem(QStringLiteral("filter"), QStringLiteral("(alID=%1)").arg(alId));
            url.setQuery(q);
            return url;
        }
    }

    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }

    QUrl url(base + QStringLiteral("/api/collections/torrents/records"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("perPage"), QString::number(limit));
    q.addQueryItem(QStringLiteral("filter"),
                   QStringLiteral("(tracker='Nyaa'&&files~'%1')").arg(escapeFilterValue(term)));
    url.setQuery(q);
    return url;
}

void SeaDexProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
                 auto parsed = parseRecordsJson(response->body, base);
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

void SeaDexProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> SeaDexProvider::parseRecordsJson(const QByteArray& jsonBytes,
                                                                              const QString& baseUrl) {
    if (jsonBytes.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from SeaDex"));
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonBytes.constData(), jsonBytes.constData() + jsonBytes.size());
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to parse SeaDex JSON: %1").arg(QString::fromUtf8(ex.what())));
    }

    if (!root.is_object()) {
        return std::unexpected(QStringLiteral("Invalid SeaDex JSON: root is not an object"));
    }

    const auto itemsIt = root.find("items");
    if (itemsIt == root.end() || !itemsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const auto& entry : *itemsIt) {
        if (!entry.is_object()) {
            continue;
        }
        if (const auto expandIt = entry.find("expand"); expandIt != entry.end() && expandIt->is_object()) {
            const QString alId = provider_utils::jsonString(entry, "alID");
            if (const auto trsIt = expandIt->find("trs"); trsIt != expandIt->end() && trsIt->is_array()) {
                for (const auto& tr : *trsIt) {
                    parseTorrentRecord(tr, base, alId, results);
                }
            }
        } else {
            parseTorrentRecord(entry, base, QString(), results);
        }
    }

    return results;
}

} // namespace btsearcher

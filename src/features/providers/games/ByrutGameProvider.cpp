// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/ByrutGameProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& baseUrl, const QString& fallback) {
    QString url = baseUrl.trimmed();
    if (url.isEmpty()) {
        url = fallback;
    }
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

bool hasHeaderIgnoreCase(const QMap<QByteArray, QByteArray>& headers, const QByteArray& name) {
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        if (it.key().compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

RequestOptions buildRequestOptions(const SiteConfig& config, const QString& baseUrl) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    if (!hasHeaderIgnoreCase(options.headers, "Referer")) {
        const QString normalized = normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
        options.headers.insert("Referer", (normalized + QLatin1Char('/')).toUtf8());
    }
    return options;
}

QString resolveRelativeUrl(const QString& rawUrl, const QString& base) {
    QString trimmed = rawUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1String("//"))) {
        return QStringLiteral("https:") + trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return base + trimmed;
    }
    return base + QLatin1Char('/') + trimmed;
}

QString jsonToString(const QJsonValue& value) {
    if (value.isString()) {
        return value.toString().trimmed();
    }
    if (value.isDouble()) {
        return QString::number(value.toInteger());
    }
    return {};
}

void appendUniqueTag(QStringList& tags, const QString& tag) {
    const QString trimmed = tag.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : tags) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    tags.append(trimmed);
}

QString extractInfoHashFromMagnet(const QString& magnetUri) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9A-Fa-f]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto match = kBtihRe.match(magnetUri);
    return match.hasMatch() ? match.captured(1).toLower() : QString{};
}

QString extractDownloadUrl(const HtmlDocument& doc, const QString& base) {
    const auto topLinks = doc.findByClass(QStringLiteral("itemtop_games"));
    for (const HtmlNode& node : topLinks) {
        if (node.tag() == QLatin1String("a")) {
            const QString href = node.attr(QStringLiteral("href")).trimmed();
            if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive)) {
                return resolveRelativeUrl(href, base);
            }
        }
    }

    const auto downLinks = doc.findByClass(QStringLiteral("itemdown_games"));
    for (const HtmlNode& node : downLinks) {
        if (node.tag() == QLatin1String("a")) {
            const QString href = node.attr(QStringLiteral("href")).trimmed();
            if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive)) {
                return resolveRelativeUrl(href, base);
            }
        }
    }

    const auto allLinks = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : allLinks) {
        const QString href = link.attr(QStringLiteral("href")).trimmed();
        if (href.contains(QLatin1String("do=download"), Qt::CaseInsensitive) &&
            !href.contains(QLatin1String("magnet=1"), Qt::CaseInsensitive)) {
            return resolveRelativeUrl(href, base);
        }
    }

    return {};
}

qint64 extractDetailSizeBytes(const HtmlDocument& doc) {
    const HtmlNode itemdownSize = doc.findFirstByClass(QStringLiteral("itemdown_size"));
    if (itemdownSize.isValid()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(itemdownSize.trimmedText());
        if (bytes > 0) {
            return bytes;
        }
    }

    const auto links = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : links) {
        const QString dataSize = link.attr(QStringLiteral("data-size")).trimmed();
        if (!dataSize.isEmpty()) {
            const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(dataSize);
            if (bytes > 0) {
                return bytes;
            }
        }
    }

    const HtmlNode distSize = doc.findFirstByClass(QStringLiteral("dist_size"));
    if (distSize.isValid()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(distSize.trimmedText());
        if (bytes > 0) {
            return bytes;
        }
    }

    return -1;
}

double extractSteamRating(const HtmlDocument& doc) {
    const HtmlNode ratingBox = doc.findFirstByClass(QStringLiteral("box-steamrating"));
    if (!ratingBox.isValid()) {
        return -1.0;
    }

    static const QRegularExpression kPercentRe(QStringLiteral(R"((\d{1,3}(?:\.\d+)?)\s*%)"));

    const HtmlNode scoreNode = ratingBox.findFirstByClass(QStringLiteral("steam-reviews__score"));
    if (scoreNode.isValid()) {
        if (const auto match = kPercentRe.match(scoreNode.trimmedText()); match.hasMatch()) {
            bool ok = false;
            const double pct = match.captured(1).toDouble(&ok);
            if (ok && pct >= 0.0 && pct <= 100.0) {
                return std::clamp(pct / 10.0, 0.0, 10.0);
            }
        }
    }

    if (const auto match = kPercentRe.match(ratingBox.trimmedText()); match.hasMatch()) {
        bool ok = false;
        const double pct = match.captured(1).toDouble(&ok);
        if (ok && pct >= 0.0 && pct <= 100.0) {
            return std::clamp(pct / 10.0, 0.0, 10.0);
        }
    }

    const HtmlNode historyScript = ratingBox.findById(QStringLiteral("steam-history-data"));
    if (historyScript.isValid()) {
        static const QRegularExpression kOverallRe(QStringLiteral(R"("overall"\s*:\s*(\d{1,3}))"));
        if (const auto match = kOverallRe.match(historyScript.innerText()); match.hasMatch()) {
            bool ok = false;
            const double pct = match.captured(1).toDouble(&ok);
            if (ok && pct >= 0.0 && pct <= 100.0) {
                return std::clamp(pct / 10.0, 0.0, 10.0);
            }
        }
    }

    return -1.0;
}

} // namespace

ByrutGameProvider::ByrutGameProvider() : m_detailCache(std::make_shared<DetailCache>()) {}

QString ByrutGameProvider::id() const {
    return QStringLiteral("byrutgame");
}

QString ByrutGameProvider::displayName() const {
    return QStringLiteral("ByrutGame");
}

QString ByrutGameProvider::defaultBaseUrl() const {
    return QStringLiteral("https://byrutgame.org");
}

QList<Category> ByrutGameProvider::supportedCategories() const {
    return {
        Category::All,
        Category::Games,
    };
}

bool ByrutGameProvider::requiresAuth() const {
    return false;
}

QUrl ByrutGameProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    QUrl url(base + QStringLiteral("/engine/ajax/controller.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("mod"), QStringLiteral("game_search"));
    urlQuery.addQueryItem(QStringLiteral("action"), QStringLiteral("suggest"));
    urlQuery.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> ByrutGameProvider::parseSuggestJson(const QByteArray& json,
                                                                                 const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from ByrutGame"));
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse ByrutGame JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from ByrutGame"));
    }

    const QJsonValue itemsVal = doc.object().value(QLatin1String("items"));
    if (!itemsVal.isArray()) {
        return QList<TorrentResult>{};
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    const QJsonArray items = itemsVal.toArray();
    QList<TorrentResult> results;
    results.reserve(items.size());

    for (const auto& entryVal : items) {
        if (!entryVal.isObject()) {
            continue;
        }
        const QJsonObject obj = entryVal.toObject();
        if (obj.value(QLatin1String("no_torrent")).toBool(false)) {
            continue;
        }

        const QString rawId = jsonToString(obj.value(QLatin1String("id")));
        const QString title = jsonToString(obj.value(QLatin1String("title")));
        const QString detailUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("url"))), base);
        if (title.isEmpty() || detailUrl.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("byrutgame:") + (!rawId.isEmpty() ? rawId : detailUrl);
        item.providerId = QStringLiteral("byrutgame");
        item.providerName = QStringLiteral("ByrutGame");
        item.title = title;
        item.detailUrl = detailUrl;
        item.posterUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("poster"))), base);
        item.category = Category::Games;

        const QString year = jsonToString(obj.value(QLatin1String("year")));
        if (!year.isEmpty()) {
            appendUniqueTag(item.extraTags, year);
        }

        const QString ruStatus = jsonToString(obj.value(QLatin1String("ru"))).toLower();
        if (ruStatus == QLatin1String("text")) {
            appendUniqueTag(item.extraTags, QStringLiteral("RU Text"));
        } else if (ruStatus == QLatin1String("voice")) {
            appendUniqueTag(item.extraTags, QStringLiteral("RU Voice"));
        } else if (!ruStatus.isEmpty() && ruStatus != QLatin1String("false") && ruStatus != QLatin1String("0")) {
            appendUniqueTag(item.extraTags, QStringLiteral("RU: ") + ruStatus);
        }

        if (obj.value(QLatin1String("lan")).toBool(false)) {
            appendUniqueTag(item.extraTags, QStringLiteral("LAN/Co-op"));
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

TorrentResult ByrutGameProvider::parseDetailHtml(const QByteArray& html, const TorrentResult& baseItem,
                                                 const QString& baseUrl) {
    TorrentResult updated = baseItem;
    if (html.trimmed().isEmpty()) {
        return updated;
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://byrutgame.org"));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return updated;
    }

    const QString downloadUrl = extractDownloadUrl(doc, base);
    if (!downloadUrl.isEmpty()) {
        updated.torrentDownloadUrl = downloadUrl;
    }

    const HtmlNode versionNode = doc.findFirstByClass(QStringLiteral("subhnamever"));
    if (versionNode.isValid()) {
        const QString versionText = versionNode.trimmedText().simplified();
        if (!versionText.isEmpty()) {
            updated.version = versionText;
            updated.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(versionText);
        }
    }

    const qint64 sizeBytes = extractDetailSizeBytes(doc);
    if (sizeBytes > 0) {
        updated.sizeBytes = sizeBytes;
    }

    const double rating = extractSteamRating(doc);
    if (rating >= 0.0) {
        updated.rating = rating;
    }

    if (updated.magnetUri.isEmpty()) {
        const auto links = doc.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                updated.magnetUri = href;
                if (updated.infoHash.isEmpty()) {
                    updated.infoHash = extractInfoHashFromMagnet(href);
                }
                break;
            }
        }
    }

    const QString preservedVersion = updated.version;
    const QString preservedVersionKey = updated.versionSortKey;
    const double preservedRating = updated.rating;

    ReleaseMetadataParser::enrich(updated);

    if (!preservedVersion.isEmpty()) {
        updated.version = preservedVersion;
        updated.versionSortKey = preservedVersionKey;
    }
    if (preservedRating >= 0.0) {
        updated.rating = preservedRating;
    }

    return updated;
}

void ByrutGameProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::Games) {
        callback(QList<TorrentResult>{});
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = buildRequestOptions(config, base);
    const int maxResults = query.maxResultsPerProvider;

    http.get(
        url, options, context,
        [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("ByrutGame request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("ByrutGame HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            auto parsed = parseSuggestJson(resp.body, base);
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

void ByrutGameProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                       QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }

    const QString detailUrl = item.detailUrl.trimmed();
    if (detailUrl.isEmpty()) {
        callback(std::unexpected(QStringLiteral("ByrutGame detail URL is empty")));
        return;
    }

    if (!item.torrentDownloadUrl.trimmed().isEmpty() && item.sizeBytes > 0) {
        callback(item);
        return;
    }

    {
        QMutexLocker lock(&m_detailCache->mutex);
        const auto it = m_detailCache->byDetailUrl.constFind(detailUrl);
        if (it != m_detailCache->byDetailUrl.cend()) {
            TorrentResult merged = item;
            const TorrentResult& cached = it.value();
            if (merged.torrentDownloadUrl.isEmpty()) {
                merged.torrentDownloadUrl = cached.torrentDownloadUrl;
            }
            if (merged.magnetUri.isEmpty()) {
                merged.magnetUri = cached.magnetUri;
            }
            if (merged.infoHash.isEmpty()) {
                merged.infoHash = cached.infoHash;
            }
            if (!cached.version.isEmpty()) {
                merged.version = cached.version;
                merged.versionSortKey = cached.versionSortKey;
            }
            if (cached.sizeBytes > 0) {
                merged.sizeBytes = cached.sizeBytes;
            }
            if (cached.rating >= 0.0) {
                merged.rating = cached.rating;
            }
            callback(std::move(merged));
            return;
        }
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = buildRequestOptions(config, base);
    auto cache = m_detailCache;

    http.get(
        QUrl(detailUrl), options, context,
        [item, detailUrl, base, cache = std::move(cache),
         cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("ByrutGame detail request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("ByrutGame HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            TorrentResult updated = parseDetailHtml(resp.body, item, base);
            {
                QMutexLocker lock(&cache->mutex);
                cache->byDetailUrl.insert(detailUrl, updated);
            }
            cb(std::move(updated));
        });
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/EztvProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTimeZone>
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

RequestOptions buildRequestOptions(const SiteConfig& config) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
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

qint64 jsonToInt64(const QJsonValue& value, qint64 fallback = -1) {
    if (value.isDouble()) {
        return value.toInteger(fallback);
    }
    if (value.isString()) {
        bool ok = false;
        const qint64 parsed = value.toString().trimmed().toLongLong(&ok);
        return ok ? parsed : fallback;
    }
    return fallback;
}

int jsonToInt(const QJsonValue& value, int fallback = -1) {
    const qint64 parsed = jsonToInt64(value, fallback);
    return parsed < 0 ? fallback : static_cast<int>(parsed);
}

QString extractImdbDigits(const QString& text) {
    static const QRegularExpression kImdbRe(QStringLiteral(R"(^(?:tt)?(\d{6,10})$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto match = kImdbRe.match(text.trimmed());
    return match.hasMatch() ? match.captured(1) : QString{};
}

QString resolveImdbIdFromQuery(const SearchQuery& query) {
    if (query.metadata.has_value()) {
        const QString metaImdb = query.metadata->imdbId.trimmed();
        if (!metaImdb.isEmpty()) {
            return metaImdb;
        }
    }
    static const QRegularExpression kExactImdbRe(QStringLiteral(R"(^tt\d{6,10}$)"),
                                                 QRegularExpression::CaseInsensitiveOption);
    const QString text = query.queryText().trimmed();
    if (kExactImdbRe.match(text).hasMatch()) {
        return text.toLower();
    }
    return {};
}

QString extractInfoHashFromMagnet(const QString& magnetUri) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9A-Fa-f]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto match = kBtihRe.match(magnetUri);
    return match.hasMatch() ? match.captured(1).toLower() : QString{};
}

int parseIntLoose(const QString& text) {
    QString digits;
    digits.reserve(text.size());
    for (const QChar ch : text) {
        if (ch.isDigit()) {
            digits.append(ch);
        }
    }
    if (digits.isEmpty()) {
        return -1;
    }
    bool ok = false;
    const int value = digits.toInt(&ok);
    return ok ? value : -1;
}

QDateTime parseRelativeAgeUtc(const QString& rawText) {
    const QString text = rawText.trimmed().toLower();
    if (text.isEmpty()) {
        return {};
    }

    static const QRegularExpression kPartRe(QStringLiteral(R"((\d+)\s*(y|yr|mo|w|wk|d|h|hr|m|min|s)\b)"));
    qint64 totalSeconds = 0;
    bool matchedAny = false;
    auto it = kPartRe.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        const qint64 count = m.captured(1).toLongLong();
        const QString unit = m.captured(2);
        matchedAny = true;
        if (unit == QLatin1String("y") || unit == QLatin1String("yr")) {
            totalSeconds += count * 365LL * 86400LL;
        } else if (unit == QLatin1String("mo")) {
            totalSeconds += count * 30LL * 86400LL;
        } else if (unit == QLatin1String("w") || unit == QLatin1String("wk")) {
            totalSeconds += count * 7LL * 86400LL;
        } else if (unit == QLatin1String("d")) {
            totalSeconds += count * 86400LL;
        } else if (unit == QLatin1String("h") || unit == QLatin1String("hr")) {
            totalSeconds += count * 3600LL;
        } else if (unit == QLatin1String("m") || unit == QLatin1String("min")) {
            totalSeconds += count * 60LL;
        } else if (unit == QLatin1String("s")) {
            totalSeconds += count;
        }
    }

    if (matchedAny) {
        return QDateTime::currentDateTimeUtc().addSecs(-totalSeconds);
    }

    const QDateTime iso = QDateTime::fromString(rawText.trimmed(), Qt::ISODate);
    return iso.isValid() ? iso.toUTC() : QDateTime{};
}

} // namespace

QString EztvProvider::id() const {
    return QStringLiteral("eztv");
}

QString EztvProvider::displayName() const {
    return QStringLiteral("EZTV");
}

QString EztvProvider::defaultBaseUrl() const {
    return QStringLiteral("https://eztvx.to");
}

QList<Category> EztvProvider::supportedCategories() const {
    return {
        Category::All,
        Category::MoviesTV,
    };
}

bool EztvProvider::requiresAuth() const {
    return false;
}

bool EztvProvider::supportsImdbDirect() const {
    return true;
}

QUrl EztvProvider::buildApiSearchUrl(const QString& imdbId, int limit, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    const QString digits = extractImdbDigits(imdbId);
    const int clampedLimit = limit > 0 ? std::clamp(limit, 1, 100) : 50;

    QUrl url(base + QStringLiteral("/api/get-torrents"));
    QUrlQuery urlQuery;
    if (!digits.isEmpty()) {
        urlQuery.addQueryItem(QStringLiteral("imdb_id"), digits);
    }
    urlQuery.addQueryItem(QStringLiteral("limit"), QString::number(clampedLimit));
    url.setQuery(urlQuery);
    return url;
}

QUrl EztvProvider::buildHtmlSearchUrl(const QString& queryText, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    QString slug = queryText.trimmed().simplified();
    slug.replace(QLatin1Char(' '), QLatin1Char('-'));
    const QByteArray encodedSlug = QUrl::toPercentEncoding(slug, "-");
    return QUrl::fromEncoded(base.toUtf8() + "/search/" + encodedSlug);
}

std::expected<QList<TorrentResult>, QString> EztvProvider::parseApiJson(const QByteArray& json,
                                                                        const QString& baseUrl) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from EZTV API"));
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse EZTV JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isObject()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from EZTV API"));
    }

    const QJsonObject root = doc.object();
    const QJsonValue torrentsVal = root.value(QLatin1String("torrents"));
    if (!torrentsVal.isArray()) {
        return QList<TorrentResult>{};
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    const QJsonArray torrents = torrentsVal.toArray();
    QList<TorrentResult> results;
    results.reserve(torrents.size());

    for (const auto& entryVal : torrents) {
        if (!entryVal.isObject()) {
            continue;
        }
        const QJsonObject obj = entryVal.toObject();

        const QString rawId = jsonToString(obj.value(QLatin1String("id")));
        const QString hash = jsonToString(obj.value(QLatin1String("hash"))).toLower();
        QString title = jsonToString(obj.value(QLatin1String("title")));
        const QString filename = jsonToString(obj.value(QLatin1String("filename")));
        if (title.isEmpty()) {
            title = filename;
        }
        if (title.isEmpty()) {
            continue;
        }

        QString magnetUrl = jsonToString(obj.value(QLatin1String("magnet_url")));
        if (magnetUrl.isEmpty() && !hash.isEmpty()) {
            magnetUrl = buildMagnetUri(hash, title);
        }

        QString infoHash = hash;
        if (infoHash.isEmpty() && !magnetUrl.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUrl);
        }

        QString detailUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("episode_url"))), base);
        if (detailUrl.isEmpty() && !rawId.isEmpty()) {
            detailUrl = base + QStringLiteral("/ep/") + rawId + QLatin1Char('/');
        }

        QString posterUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("large_screenshot"))), base);
        if (posterUrl.isEmpty()) {
            posterUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("small_screenshot"))), base);
        }

        QString imdbId;
        const QString rawImdb = jsonToString(obj.value(QLatin1String("imdb_id")));
        if (!rawImdb.isEmpty() && rawImdb != QLatin1String("0")) {
            imdbId = rawImdb.startsWith(QLatin1String("tt"), Qt::CaseInsensitive) ? rawImdb.toLower()
                                                                                  : QStringLiteral("tt") + rawImdb;
        }

        TorrentResult item;
        item.id = QStringLiteral("eztv:") + (!rawId.isEmpty() ? rawId : infoHash);
        item.providerId = QStringLiteral("eztv");
        item.providerName = QStringLiteral("EZTV");
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = magnetUrl;
        item.torrentDownloadUrl = resolveRelativeUrl(jsonToString(obj.value(QLatin1String("torrent_url"))), base);
        item.infoHash = infoHash;
        item.category = Category::MoviesTV;
        item.sizeBytes = jsonToInt64(obj.value(QLatin1String("size_bytes")), -1);
        item.seeders = jsonToInt(obj.value(QLatin1String("seeds")), -1);
        item.leechers = jsonToInt(obj.value(QLatin1String("peers")), -1);
        item.posterUrl = posterUrl;
        item.imdbId = imdbId;

        const qint64 releasedUnix = jsonToInt64(obj.value(QLatin1String("date_released_unix")), 0);
        if (releasedUnix > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(releasedUnix, QTimeZone::utc());
        }

        ReleaseMetadataParser::enrich(item);
        if (!imdbId.isEmpty()) {
            item.imdbId = imdbId;
        }
        results.append(std::move(item));
    }

    return results;
}

std::expected<QList<TorrentResult>, QString> EztvProvider::parseSearchHtml(const QByteArray& html,
                                                                           const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from EZTV"));
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse EZTV HTML document"));
    }

    static const QRegularExpression kEpIdRe(QStringLiteral(R"(/ep/(\d+)/)"));

    const auto rows = doc.findByClass(QStringLiteral("forum_header_border"));
    QList<TorrentResult> results;

    for (const HtmlNode& row : rows) {
        if (row.tag() != QLatin1String("tr")) {
            continue;
        }

        const HtmlNode titleLink = row.findFirstByClass(QStringLiteral("epinfo"));
        if (!titleLink.isValid()) {
            continue;
        }

        const QString title = titleLink.trimmedText().simplified();
        const QString detailUrl = resolveRelativeUrl(titleLink.attr(QStringLiteral("href")), base);
        if (title.isEmpty()) {
            continue;
        }

        QString magnetUri;
        QString torrentDownloadUrl;
        const auto links = row.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                magnetUri = href;
            } else if (torrentDownloadUrl.isEmpty() &&
                       (link.hasClass(QStringLiteral("download_1")) ||
                        href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive))) {
                torrentDownloadUrl = resolveRelativeUrl(href, base);
            }
        }

        QList<HtmlNode> tds;
        for (const HtmlNode& child : row.children()) {
            if (child.tag() == QLatin1String("td")) {
                tds.append(child);
            }
        }

        qint64 sizeBytes = -1;
        QDateTime uploadTime;
        int seeders = -1;

        for (qsizetype i = 0; i < tds.size(); ++i) {
            const HtmlNode& td = tds.at(i);
            const QString text = td.trimmedText().simplified();
            if (text.isEmpty() || text == title) {
                continue;
            }
            if (td.hasClass(QStringLiteral("forum_thread_post_end")) || i == tds.size() - 1) {
                const int parsedSeeders = parseIntLoose(text);
                if (parsedSeeders >= 0) {
                    seeders = parsedSeeders;
                    continue;
                }
            }
            if (sizeBytes < 0) {
                const qint64 parsedSize = ReleaseMetadataParser::parseSizeToBytes(text);
                if (parsedSize > 0) {
                    sizeBytes = parsedSize;
                    continue;
                }
            }
            if (!uploadTime.isValid()) {
                const QDateTime parsedAge = parseRelativeAgeUtc(text);
                if (parsedAge.isValid()) {
                    uploadTime = parsedAge;
                }
            }
        }

        QString epId;
        if (const auto m = kEpIdRe.match(detailUrl); m.hasMatch()) {
            epId = m.captured(1);
        }
        const QString infoHash = extractInfoHashFromMagnet(magnetUri);

        QString idSuffix = epId;
        if (idSuffix.isEmpty()) {
            idSuffix = !infoHash.isEmpty() ? infoHash : detailUrl;
        }

        TorrentResult item;
        item.id = QStringLiteral("eztv:") + idSuffix;
        item.providerId = QStringLiteral("eztv");
        item.providerName = QStringLiteral("EZTV");
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = magnetUri;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.infoHash = infoHash;
        item.category = Category::MoviesTV;
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.uploadTime = uploadTime;

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void EztvProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                          SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::MoviesTV) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString imdbId = resolveImdbIdFromQuery(query);
    const QString term = query.queryText().trimmed();
    if (imdbId.isEmpty() && term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;
    const bool useApi = !imdbId.isEmpty();
    const QUrl url = useApi ? buildApiSearchUrl(imdbId, maxResults, base) : buildHtmlSearchUrl(term, base);

    http.get(
        url, options, context,
        [base, maxResults, useApi,
         cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("EZTV request was blocked by Cloudflare/anti-bot protection. "
                                                  "Try searching by IMDb ID (e.g. tt0944947) for the direct API.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("EZTV HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            auto parsed = useApi ? parseApiJson(resp.body, base) : parseSearchHtml(resp.body, base);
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

void EztvProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                  QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);

    if (!callback) {
        return;
    }

    TorrentResult updated = item;
    if (updated.magnetUri.isEmpty() && !updated.infoHash.isEmpty()) {
        updated.magnetUri = buildMagnetUri(updated.infoHash, updated.title);
    } else if (updated.infoHash.isEmpty() && !updated.magnetUri.isEmpty()) {
        updated.infoHash = extractInfoHashFromMagnet(updated.magnetUri);
    }
    callback(std::move(updated));
}

} // namespace btsearcher

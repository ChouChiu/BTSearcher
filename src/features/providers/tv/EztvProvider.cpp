// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/EztvProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/domain/JsonUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString extractImdbDigits(const QString& text) {
    static const RE2 kImdbRe(R"((?i)^(?:tt)?(\d{6,10})$)");
    std::string cap;
    if (RE2::FullMatch(text.trimmed().toStdString(), kImdbRe, &cap)) {
        return QString::fromStdString(cap);
    }
    return {};
}

QString resolveImdbIdFromQuery(const SearchQuery& query) {
    if (query.metadata.has_value()) {
        const QString metaImdb = query.metadata->imdbId.trimmed();
        if (!metaImdb.isEmpty()) {
            return metaImdb;
        }
    }
    static const RE2 kExactImdbRe(R"((?i)^tt\d{6,10}$)");
    const QString text = query.queryText().trimmed();
    if (RE2::FullMatch(text.toStdString(), kExactImdbRe)) {
        return text.toLower();
    }
    return {};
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

    static const RE2 kPartRe(R"((\d+)\s*(y|yr|mo|w|wk|d|h|hr|m|min|s)\b)");
    const std::string utf8 = text.toStdString();
    re2::StringPiece input(utf8);
    qint64 totalSeconds = 0;
    bool matchedAny = false;
    qint64 count = 0;
    std::string unit;
    while (RE2::FindAndConsume(&input, kPartRe, &count, &unit)) {
        matchedAny = true;
        if (unit == "y" || unit == "yr") {
            totalSeconds += count * 365LL * 86400LL;
        } else if (unit == "mo") {
            totalSeconds += count * 30LL * 86400LL;
        } else if (unit == "w" || unit == "wk") {
            totalSeconds += count * 7LL * 86400LL;
        } else if (unit == "d") {
            totalSeconds += count * 86400LL;
        } else if (unit == "h" || unit == "hr") {
            totalSeconds += count * 3600LL;
        } else if (unit == "m" || unit == "min") {
            totalSeconds += count * 60LL;
        } else if (unit == "s") {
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
    return {Category::MoviesTV};
}

bool EztvProvider::supportsImdbDirect() const {
    return true;
}

QUrl EztvProvider::buildApiSearchUrl(const QString& imdbId, int limit, const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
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
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    QString slug = queryText.trimmed().simplified();
    slug.replace(QLatin1Char(' '), QLatin1Char('-'));
    const QByteArray encodedSlug = QUrl::toPercentEncoding(slug, "-");
    return QUrl::fromEncoded(base.toUtf8() + "/search/" + encodedSlug);
}

std::expected<QList<TorrentResult>, QString> EztvProvider::parseApiJson(const QByteArray& rawJson,
                                                                        const QString& baseUrl) {
    if (rawJson.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty response from EZTV API"));
    }

    const json root = json::parse(rawJson.constData(), rawJson.constData() + rawJson.size(), nullptr, false);
    if (root.is_discarded()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse EZTV JSON"));
    }
    if (!root.is_object()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Unexpected JSON payload from EZTV API"));
    }

    const auto torrentsIt = root.find("torrents");
    if (torrentsIt == root.end() || !torrentsIt->is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(torrentsIt->size()));

    for (const json& obj : *torrentsIt) {
        if (!obj.is_object()) {
            continue;
        }

        const QString rawId = jsonString(obj, "id").trimmed();
        const QString hash = jsonString(obj, "hash").trimmed().toLower();
        QString title = jsonString(obj, "title").trimmed();
        const QString filename = jsonString(obj, "filename").trimmed();
        if (title.isEmpty()) {
            title = filename;
        }
        if (title.isEmpty()) {
            continue;
        }

        QString magnetUrl = jsonString(obj, "magnet_url").trimmed();
        if (magnetUrl.isEmpty() && !hash.isEmpty()) {
            magnetUrl = buildMagnetUri(hash, title);
        }

        QString infoHash = hash;
        if (infoHash.isEmpty() && !magnetUrl.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUrl);
        }

        QString detailUrl = provider_utils::resolveUrl(base, jsonString(obj, "episode_url"));
        if (detailUrl.isEmpty() && !rawId.isEmpty()) {
            detailUrl = base + QStringLiteral("/ep/") + rawId + QLatin1Char('/');
        }

        QString posterUrl = provider_utils::resolveUrl(base, jsonString(obj, "large_screenshot"));
        if (posterUrl.isEmpty()) {
            posterUrl = provider_utils::resolveUrl(base, jsonString(obj, "small_screenshot"));
        }

        QString imdbId;
        const QString rawImdb = jsonString(obj, "imdb_id").trimmed();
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
        item.torrentDownloadUrl = provider_utils::resolveUrl(base, jsonString(obj, "torrent_url"));
        item.infoHash = infoHash;
        item.category = Category::MoviesTV;
        item.sizeBytes = jsonInt64(obj, "size_bytes", -1);
        const int seeds = jsonInt(obj, "seeds", -1);
        const int peers = jsonInt(obj, "peers", -1);
        item.seeders = seeds >= 0 ? seeds : -1;
        item.leechers = peers >= 0 ? peers : -1;
        item.posterUrl = posterUrl;
        item.imdbId = imdbId;

        const qint64 releasedUnix = jsonInt64(obj, "date_released_unix", 0);
        if (releasedUnix > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(releasedUnix, QTimeZone(0));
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
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty response from EZTV"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QStringLiteral("https://eztvx.to"));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse EZTV HTML document"));
    }

    static const RE2 kEpIdRe(R"(/ep/(\d+)/)");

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
        const QString detailUrl = provider_utils::resolveUrl(base, titleLink.attr(QStringLiteral("href")));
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
                torrentDownloadUrl = provider_utils::resolveUrl(base, href);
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
        std::string epCap;
        if (RE2::PartialMatch(detailUrl.toStdString(), kEpIdRe, &epCap)) {
            epId = QString::fromStdString(epCap);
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
    if (imdbId.isEmpty() || extractImdbDigits(imdbId).isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config);
    const int maxResults = query.maxResultsPerProvider;
    const QUrl url = buildApiSearchUrl(imdbId, maxResults, base);
    const QString providerDisplayName = displayName();

    http.get(url, options, context,
             [base, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, resp)));
                     return;
                 }

                 auto parsed = parseApiJson(resp.body, base);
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

} // namespace btsearcher

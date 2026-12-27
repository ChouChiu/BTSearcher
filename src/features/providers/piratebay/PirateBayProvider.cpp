// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/piratebay/PirateBayProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>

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

int mapCategoryToTpbCode(Category category) {
    switch (category) {
    case Category::MoviesTV:
        return 200;
    case Category::Music:
        return 100;
    case Category::Software:
        return 300;
    case Category::Games:
        return 400;
    case Category::Books:
        return 601;
    case Category::All:
    case Category::Anime:
    case Category::Other:
    default:
        return 0;
    }
}

Category mapTpbCodeToCategory(int code) {
    if (code == 102) {
        return Category::Books;
    }
    if (code >= 100 && code < 200) {
        return Category::Music;
    }
    if (code >= 200 && code < 300) {
        return Category::MoviesTV;
    }
    if (code >= 300 && code < 400) {
        return Category::Software;
    }
    if (code >= 400 && code < 500) {
        return Category::Games;
    }
    if (code == 601 || code == 602) {
        return Category::Books;
    }
    return Category::Other;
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

bool isZeroHash(const QString& hash) {
    return std::ranges::all_of(hash, [](QChar ch) { return ch == QLatin1Char('0'); });
}

bool hasAtLeastTwoAsciiAlnum(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        const char16_t code = ch.unicode();
        const bool isAsciiAlnum =
            (code >= u'a' && code <= u'z') || (code >= u'A' && code <= u'Z') || (code >= u'0' && code <= u'9');
        if (isAsciiAlnum && ++count >= 2) {
            return true;
        }
    }
    return false;
}

} // namespace

QString PirateBayProvider::id() const {
    return QStringLiteral("piratebay");
}

QString PirateBayProvider::displayName() const {
    return QStringLiteral("The Pirate Bay");
}

QString PirateBayProvider::defaultBaseUrl() const {
    return QStringLiteral("https://apibay.org");
}

QList<Category> PirateBayProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Books, Category::Games,
        Category::Music, Category::Software, Category::Anime,
    };
}

bool PirateBayProvider::requiresAuth() const {
    return false;
}

bool PirateBayProvider::supportsImdbDirect() const {
    return true;
}

QString PirateBayProvider::selectSearchTerm(const SearchQuery& query) {
    if (query.metadata.has_value()) {
        QString imdb = query.metadata->imdbId.trimmed();
        if (!imdb.isEmpty()) {
            return imdb;
        }
    }

    QString queryText = query.queryText().trimmed();
    if (hasAtLeastTwoAsciiAlnum(queryText)) {
        return queryText;
    }

    if (query.metadata.has_value()) {
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmedAlias = alias.trimmed();
            if (hasAtLeastTwoAsciiAlnum(trimmedAlias)) {
                return trimmedAlias;
            }
        }
        QString origTitle = query.metadata->originalTitle.trimmed();
        if (hasAtLeastTwoAsciiAlnum(origTitle)) {
            return origTitle;
        }
    }

    return {};
}

QUrl PirateBayProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://apibay.org"));
    const QString term = selectSearchTerm(query);

    QUrl url(base + QStringLiteral("/q.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), term);
    urlQuery.addQueryItem(QStringLiteral("cat"), QString::number(mapCategoryToTpbCode(query.category)));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> PirateBayProvider::parseSearchJson(const QByteArray& json,
                                                                                const QString& baseUrl) {
    Q_UNUSED(baseUrl);

    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from The Pirate Bay API"));
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(QStringLiteral("Failed to parse The Pirate Bay JSON: %1").arg(parseError.errorString()));
    }
    if (!doc.isArray()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from The Pirate Bay API"));
    }

    const QJsonArray array = doc.array();
    if (array.isEmpty()) {
        return QList<TorrentResult>{};
    }

    // Handle TPB empty-result sentinel: [{"id":"0","name":"No results returned",...}]
    if (array.size() == 1 && array.first().isObject()) {
        const QJsonObject first = array.first().toObject();
        const QString firstId = jsonToString(first.value(QLatin1String("id")));
        const QString firstName = jsonToString(first.value(QLatin1String("name")));
        const QString firstHash = jsonToString(first.value(QLatin1String("info_hash")));
        if (firstId == QLatin1String("0") &&
            (firstName.compare(QLatin1String("No results returned"), Qt::CaseInsensitive) == 0 ||
             isZeroHash(firstHash))) {
            return QList<TorrentResult>{};
        }
    }

    QList<TorrentResult> results;
    results.reserve(array.size());

    for (const auto entryVal : array) {
        if (!entryVal.isObject()) {
            continue;
        }
        const QJsonObject obj = entryVal.toObject();
        const QString rawId = jsonToString(obj.value(QLatin1String("id")));
        const QString name = jsonToString(obj.value(QLatin1String("name")));
        const QString infoHash = jsonToString(obj.value(QLatin1String("info_hash"))).toLower();

        if (rawId == QLatin1String("0") &&
            (name.compare(QLatin1String("No results returned"), Qt::CaseInsensitive) == 0 || isZeroHash(infoHash))) {
            continue;
        }
        if (name.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("piratebay:") + (rawId.isEmpty() ? infoHash : rawId);
        item.providerId = QStringLiteral("piratebay");
        item.providerName = QStringLiteral("The Pirate Bay");
        item.title = name;
        if (!rawId.isEmpty()) {
            item.detailUrl = QStringLiteral("https://thepiratebay.org/description.php?id=") + rawId;
        }
        if (!isZeroHash(infoHash)) {
            item.infoHash = infoHash;
            item.magnetUri = buildMagnetUri(infoHash, name);
        }

        item.sizeBytes = jsonToInt64(obj.value(QLatin1String("size")), -1);
        item.seeders = jsonToInt(obj.value(QLatin1String("seeders")), -1);
        item.leechers = jsonToInt(obj.value(QLatin1String("leechers")), -1);

        const qint64 addedEpoch = jsonToInt64(obj.value(QLatin1String("added")), 0);
        if (addedEpoch > 0) {
            item.uploadTime = QDateTime::fromSecsSinceEpoch(addedEpoch, QTimeZone::utc());
        }

        const int tpbCategory = jsonToInt(obj.value(QLatin1String("category")), 0);
        item.category = mapTpbCodeToCategory(tpbCategory);

        const QString imdb = jsonToString(obj.value(QLatin1String("imdb")));
        if (!imdb.isEmpty() && imdb != QLatin1String("0")) {
            item.imdbId = imdb.toLower();
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void PirateBayProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = buildRequestOptions(config);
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
                cb(std::unexpected(QStringLiteral("The Pirate Bay API request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("The Pirate Bay HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            auto parsed = parseSearchJson(resp.body, base);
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

void PirateBayProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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
    }
    callback(std::move(updated));
}

} // namespace btsearcher

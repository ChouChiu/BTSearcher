// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/MikanProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrlQuery>

#include <pugixml.hpp>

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
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return base + trimmed;
    }
    return base + QLatin1Char('/') + trimmed;
}

QString extractHexInfoHash(const QString& text) {
    static const QRegularExpression kHash40Re(QStringLiteral(R"((?<![0-9A-Fa-f])([0-9A-Fa-f]{40})(?![0-9A-Fa-f]))"));
    const auto match = kHash40Re.match(text);
    return match.hasMatch() ? match.captured(1).toLower() : QString{};
}

QDateTime parseMikanPubDateUtc(const QString& rawDate) {
    const QString trimmed = rawDate.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (dt.isValid()) {
        if (dt.timeSpec() == Qt::LocalTime) {
            return QDateTime(dt.date(), dt.time(), QTimeZone::utc());
        }
        return dt.toUTC();
    }

    dt = QDateTime::fromString(trimmed, Qt::RFC2822Date);
    return dt.isValid() ? dt.toUTC() : QDateTime{};
}

qint64 parsePositiveInt64(const char* rawText) {
    if (rawText == nullptr || rawText[0] == '\0') {
        return -1;
    }
    bool ok = false;
    const qint64 value = QString::fromUtf8(rawText).trimmed().toLongLong(&ok);
    return (ok && value >= 0) ? value : -1;
}

} // namespace

QString MikanProvider::id() const {
    return QStringLiteral("mikan");
}

QString MikanProvider::displayName() const {
    return QStringLiteral("Mikan");
}

QString MikanProvider::defaultBaseUrl() const {
    return QStringLiteral("https://mikanani.me");
}

QList<Category> MikanProvider::supportedCategories() const {
    return {
        Category::All,
        Category::Anime,
    };
}

bool MikanProvider::requiresAuth() const {
    return false;
}

QUrl MikanProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://mikanani.me"));
    QUrl url(base + QStringLiteral("/RSS/Search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("searchstr"), query.queryText().trimmed());
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> MikanProvider::parseRssXml(const QByteArray& xml, const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from Mikan"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse Mikan RSS XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid Mikan RSS XML: missing <channel> element"));
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://mikanani.me"));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString link = resolveRelativeUrl(QString::fromUtf8(itemNode.child_value("link")), base);
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();

        const pugi::xml_node enclosure = itemNode.child("enclosure");
        const QString enclosureUrl = resolveRelativeUrl(QString::fromUtf8(enclosure.attribute("url").value()), base);
        qint64 sizeBytes = parsePositiveInt64(enclosure.attribute("length").value());

        const pugi::xml_node torrentNode = itemNode.child("torrent");
        if (sizeBytes < 0 && torrentNode) {
            sizeBytes = parsePositiveInt64(torrentNode.child_value("contentLength"));
        }

        QString pubDateStr;
        if (torrentNode) {
            pubDateStr = QString::fromUtf8(torrentNode.child_value("pubDate")).trimmed();
        }
        if (pubDateStr.isEmpty()) {
            pubDateStr = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        }

        QString detailUrl = link;
        if (detailUrl.isEmpty() && torrentNode) {
            detailUrl = resolveRelativeUrl(QString::fromUtf8(torrentNode.child_value("link")), base);
        }

        QString infoHash = extractHexInfoHash(enclosureUrl);
        if (infoHash.isEmpty()) {
            infoHash = extractHexInfoHash(detailUrl);
        }
        if (infoHash.isEmpty()) {
            infoHash = extractHexInfoHash(guid);
        }

        QString idSuffix = infoHash;
        if (idSuffix.isEmpty()) {
            idSuffix = !detailUrl.isEmpty() ? detailUrl : title;
        }

        TorrentResult item;
        item.id = QStringLiteral("mikan:") + idSuffix;
        item.providerId = QStringLiteral("mikan");
        item.providerName = QStringLiteral("Mikan");
        item.title = title;
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = enclosureUrl;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.category = Category::Anime;
        item.sizeBytes = sizeBytes;
        item.uploadTime = parseMikanPubDateUtc(pubDateStr);

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void MikanProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                           SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.category != Category::All && query.category != Category::Anime) {
        callback(QList<TorrentResult>{});
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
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
                cb(std::unexpected(QStringLiteral("Mikan request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("Mikan HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            auto parsed = parseRssXml(resp.body, base);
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

void MikanProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

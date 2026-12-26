// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/nyaa/NyaaProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrlQuery>

#include <pugixml.hpp>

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

QString mapCategoryToNyaaParam(Category category) {
    switch (category) {
    case Category::Anime:
        return QStringLiteral("1_0");
    case Category::Music:
        return QStringLiteral("2_0");
    case Category::Books:
        return QStringLiteral("3_0");
    case Category::MoviesTV:
        return QStringLiteral("4_0");
    case Category::Software:
    case Category::Games:
        return QStringLiteral("6_0");
    case Category::All:
    case Category::Other:
    default:
        return QStringLiteral("0_0");
    }
}

Category mapNyaaCategory(const QString& categoryId, const QString& categoryName) {
    const QString id = categoryId.trimmed();
    if (id.startsWith(QLatin1String("1_"))) {
        return Category::Anime;
    }
    if (id.startsWith(QLatin1String("2_"))) {
        return Category::Music;
    }
    if (id.startsWith(QLatin1String("3_"))) {
        return Category::Books;
    }
    if (id.startsWith(QLatin1String("4_"))) {
        return Category::MoviesTV;
    }
    if (id == QLatin1String("6_2")) {
        return Category::Games;
    }
    if (id.startsWith(QLatin1String("6_"))) {
        return Category::Software;
    }

    const QString lower = categoryName.trimmed().toLower();
    if (lower.startsWith(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.startsWith(QLatin1String("audio"))) {
        return Category::Music;
    }
    if (lower.startsWith(QLatin1String("literature"))) {
        return Category::Books;
    }
    if (lower.startsWith(QLatin1String("live action"))) {
        return Category::MoviesTV;
    }
    if (lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }
    if (lower.startsWith(QLatin1String("software"))) {
        return Category::Software;
    }

    return Category::Other;
}

QDateTime parseRfc2822Utc(const QString& rawDate) {
    const QString trimmed = rawDate.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    QDateTime dt = QDateTime::fromString(trimmed, Qt::RFC2822Date);
    if (dt.isValid()) {
        return dt.toUTC();
    }

    // Handle "-0000" / "GMT" variants if Qt's parser rejects them.
    QString normalized = trimmed;
    if (normalized.endsWith(QLatin1String("-0000"))) {
        normalized.replace(normalized.size() - 5, 5, QLatin1String("+0000"));
        dt = QDateTime::fromString(normalized, Qt::RFC2822Date);
        if (dt.isValid()) {
            return dt.toUTC();
        }
    }

    return {};
}

QString resolveRelativeUrl(const QString& rawUrl, const QString& base) {
    const QString trimmed = rawUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return base + trimmed;
    }
    return base + QLatin1Char('/') + trimmed;
}

int parseIntStrict(const QString& text) {
    bool ok = false;
    const int value = text.trimmed().toInt(&ok);
    return ok ? value : -1;
}

} // namespace

QString NyaaProvider::id() const {
    return QStringLiteral("nyaa");
}

QString NyaaProvider::displayName() const {
    return QStringLiteral("Nyaa");
}

QString NyaaProvider::defaultBaseUrl() const {
    return QStringLiteral("https://nyaa.si");
}

QList<Category> NyaaProvider::supportedCategories() const {
    return {
        Category::All,
        Category::Anime,
        Category::Books,
        Category::Games,
        Category::Music,
        Category::Software,
        Category::MoviesTV,
    };
}

bool NyaaProvider::requiresAuth() const {
    return false;
}

QUrl NyaaProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://nyaa.si"));
    QUrl url(base + QStringLiteral("/"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("page"), QStringLiteral("rss"));
    urlQuery.addQueryItem(QStringLiteral("q"), query.queryText().trimmed());
    urlQuery.addQueryItem(QStringLiteral("c"), mapCategoryToNyaaParam(query.category));
    url.setQuery(urlQuery);
    return url;
}

std::expected<QList<TorrentResult>, QString> NyaaProvider::parseRssXml(
    const QByteArray& xml,
    const QString& baseUrl
) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS response from Nyaa"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(
        xml.constData(),
        static_cast<std::size_t>(xml.size())
    );
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse Nyaa RSS XML: %1").arg(QString::fromUtf8(parseRes.description()))
        );
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid Nyaa RSS XML: missing <channel> element"));
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://nyaa.si"));
    static const QRegularExpression kViewIdRe(QStringLiteral(R"(/view/(\d+))"));

    QList<TorrentResult> results;
    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString title = QString::fromUtf8(itemNode.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString torrentLink = resolveRelativeUrl(
            QString::fromUtf8(itemNode.child_value("link")),
            base
        );
        const QString guid = resolveRelativeUrl(
            QString::fromUtf8(itemNode.child_value("guid")),
            base
        );
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        const QString seedersText = QString::fromUtf8(itemNode.child_value("nyaa:seeders")).trimmed();
        const QString leechersText = QString::fromUtf8(itemNode.child_value("nyaa:leechers")).trimmed();
        const QString infoHash = QString::fromUtf8(itemNode.child_value("nyaa:infoHash")).trimmed().toLower();
        const QString sizeText = QString::fromUtf8(itemNode.child_value("nyaa:size")).trimmed();
        const QString categoryName = QString::fromUtf8(itemNode.child_value("nyaa:category")).trimmed();
        const QString categoryId = QString::fromUtf8(itemNode.child_value("nyaa:categoryId")).trimmed();

        QString viewId;
        if (const auto m = kViewIdRe.match(guid); m.hasMatch()) {
            viewId = m.captured(1);
        }

        TorrentResult item;
        item.id = QStringLiteral("nyaa:")
            + (!viewId.isEmpty() ? viewId : (!infoHash.isEmpty() ? infoHash : guid));
        item.providerId = QStringLiteral("nyaa");
        item.providerName = QStringLiteral("Nyaa");
        item.title = title;
        item.detailUrl = guid;
        item.torrentDownloadUrl = torrentLink;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.category = mapNyaaCategory(categoryId, categoryName);
        item.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(sizeText);
        item.seeders = parseIntStrict(seedersText);
        item.leechers = parseIntStrict(leechersText);
        item.uploadTime = parseRfc2822Utc(pubDate);

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

void NyaaProvider::search(
    const SearchQuery& query,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    SearchCallback callback
) {
    if (!callback) {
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
        url,
        options,
        context,
        [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("Nyaa request was blocked by anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("Nyaa HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)
                ));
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
        }
    );
}

void NyaaProvider::resolveDetails(
    const TorrentResult& item,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    DetailCallback callback
) {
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

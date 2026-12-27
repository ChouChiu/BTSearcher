// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/torznab/TorznabProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#include <pugixml.hpp>

#include <algorithm>
#include <string_view>
#include <utility>

namespace btsearcher {
namespace {

RequestOptions buildRequestOptions(const SiteConfig& config) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    return options;
}

QString formatHttpError(const QString& providerName, const HttpResponse& response) {
    if (response.isCloudflareOrBlocked) {
        return QStringLiteral("%1 request blocked or Cloudflare challenge (HTTP %2)")
            .arg(providerName)
            .arg(response.statusCode);
    }
    if (!response.errorString.isEmpty()) {
        return QStringLiteral("%1 request failed: %2").arg(providerName, response.errorString);
    }
    return QStringLiteral("%1 returned HTTP %2").arg(providerName).arg(response.statusCode);
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString normalizeImdbId(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    static const QRegularExpression kTtRe(QStringLiteral(R"(^(?:tt)?(\d{5,10})$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    const auto m = kTtRe.match(trimmed);
    if (!m.hasMatch()) {
        return {};
    }
    return QStringLiteral("tt") + m.captured(1);
}

QString stripImdbPrefix(const QString& imdbId) {
    QString trimmed = imdbId.trimmed();
    if (trimmed.startsWith(QLatin1String("tt"), Qt::CaseInsensitive)) {
        trimmed.remove(0, 2);
    }
    static const QRegularExpression kDigitsRe(QStringLiteral(R"(^\d{5,10}$)"));
    return kDigitsRe.match(trimmed).hasMatch() ? trimmed : QString{};
}

QString torznabCatParam(Category category) {
    switch (category) {
    case Category::MoviesTV:
        return QStringLiteral("2000,5000");
    case Category::Books:
        return QStringLiteral("7000");
    case Category::Games:
        return QStringLiteral("1000,4050");
    case Category::Music:
        return QStringLiteral("3000");
    case Category::Software:
        return QStringLiteral("4000");
    case Category::Anime:
        return QStringLiteral("5070");
    case Category::All:
    case Category::Other:
        return {};
    }
    return {};
}

Category mapTorznabCategories(const QList<int>& categoryIds, const QString& fallbackText) {
    // Check specific subcategories before broad parent categories (e.g. 5070 Anime before 5000 TV,
    // 4050 PC Games before 4000 PC Software).
    for (int cat : categoryIds) {
        if (cat == 5070) {
            return Category::Anime;
        }
    }
    for (int cat : categoryIds) {
        if (cat == 4050 || (cat >= 1000 && cat < 2000)) {
            return Category::Games;
        }
    }
    for (int cat : categoryIds) {
        if (cat >= 7000 && cat < 8000) {
            return Category::Books;
        }
    }
    for (int cat : categoryIds) {
        if ((cat >= 2000 && cat < 3000) || (cat >= 5000 && cat < 6000)) {
            return Category::MoviesTV;
        }
    }
    for (int cat : categoryIds) {
        if (cat >= 3000 && cat < 4000) {
            return Category::Music;
        }
    }
    for (int cat : categoryIds) {
        if (cat >= 4000 && cat < 5000) {
            return Category::Software;
        }
    }

    const QString lower = fallbackText.trimmed().toLower();
    if (lower.isEmpty()) {
        return Category::Other;
    }
    if (lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QLatin1String("game")) || lower.contains(QLatin1String("console"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("book")) || lower.contains(QLatin1String("ebook")) ||
        lower.contains(QLatin1String("comic"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("movie")) || lower.contains(QLatin1String("tv")) ||
        lower.contains(QLatin1String("video"))) {
        return Category::MoviesTV;
    }
    if (lower.contains(QLatin1String("audio")) || lower.contains(QLatin1String("music"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("pc")) || lower.contains(QLatin1String("software")) ||
        lower.contains(QLatin1String("app"))) {
        return Category::Software;
    }
    return Category::Other;
}

bool isTorznabAttrNode(const pugi::xml_node& node) {
    const std::string_view name(node.name());
    return name == "torznab:attr" || name == "newznab:attr";
}

qint64 parseBytesString(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return -1;
    }
    bool ok = false;
    const qint64 direct = trimmed.toLongLong(&ok);
    if (ok && direct >= 0) {
        return direct;
    }
    return ReleaseMetadataParser::parseSizeToBytes(trimmed);
}

QDateTime parsePubDate(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(trimmed, Qt::RFC2822Date);
    if (dt.isValid()) {
        return dt.toUTC();
    }
    dt = QDateTime::fromString(trimmed, Qt::ISODate);
    return dt.isValid() ? dt.toUTC() : QDateTime{};
}

} // namespace

TorznabProvider::TorznabProvider(const SiteConfig& config)
    : m_configId(config.id.trimmed()), m_displayName(config.displayName.trimmed()),
      m_defaultBaseUrl(config.effectiveBaseUrl()), m_defaultApiKey(config.apiKey.trimmed()),
      m_requiresAuth(config.requiresAuth) {}

QString TorznabProvider::id() const {
    return !m_configId.isEmpty() ? m_configId : QString::fromLatin1(kDefaultId);
}

QString TorznabProvider::displayName() const {
    return !m_displayName.isEmpty() ? m_displayName : QString::fromLatin1(kDefaultDisplayName);
}

QString TorznabProvider::defaultBaseUrl() const {
    return m_defaultBaseUrl;
}

QList<Category> TorznabProvider::supportedCategories() const {
    return allCategories(true);
}

bool TorznabProvider::requiresAuth() const {
    return m_requiresAuth;
}

bool TorznabProvider::supportsImdbDirect() const {
    return true;
}

bool TorznabProvider::supportsIsbnDirect() const {
    return true;
}

void TorznabProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                             SearchCallback callback) {
    if (!callback) {
        return;
    }

    QString baseUrl = config.effectiveBaseUrl();
    if (baseUrl.isEmpty()) {
        baseUrl = m_defaultBaseUrl;
    }
    if (baseUrl.isEmpty()) {
        callback(std::unexpected(QStringLiteral("Torznab endpoint URL is not configured")));
        return;
    }

    const QString apiKey = !config.apiKey.trimmed().isEmpty() ? config.apiKey.trimmed() : m_defaultApiKey;

    QString imdbId;
    QString isbn;
    bool isTvMetadata = false;
    if (query.metadata.has_value()) {
        imdbId = query.metadata->imdbId.trimmed();
        isbn = query.metadata->isbn.trimmed();
        isTvMetadata = (query.metadata->idType == MetadataIdType::TmdbTv);
    }
    if (imdbId.isEmpty()) {
        imdbId = normalizeImdbId(query.rawQuery);
    }
    const QString imdbDigits = stripImdbPrefix(imdbId);
    const QString textQuery = query.queryText().trimmed();

    if (textQuery.isEmpty() && imdbDigits.isEmpty() && isbn.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    QUrl url(baseUrl);
    QUrlQuery urlQuery(url);

    QString searchMode = QStringLiteral("search");
    if (query.category == Category::Books || !isbn.isEmpty()) {
        searchMode = QStringLiteral("book");
        urlQuery.addQueryItem(QStringLiteral("t"), searchMode);
        if (!apiKey.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("apikey"), apiKey);
        }
        urlQuery.addQueryItem(QStringLiteral("q"), !isbn.isEmpty() ? isbn : textQuery);
    } else if (isTvMetadata) {
        searchMode = QStringLiteral("tvsearch");
        urlQuery.addQueryItem(QStringLiteral("t"), searchMode);
        if (!apiKey.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("apikey"), apiKey);
        }
        if (!imdbDigits.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("imdbid"), imdbDigits);
        } else {
            urlQuery.addQueryItem(QStringLiteral("q"), textQuery);
        }
    } else if (query.category == Category::MoviesTV || !imdbDigits.isEmpty()) {
        searchMode = QStringLiteral("movie");
        urlQuery.addQueryItem(QStringLiteral("t"), searchMode);
        if (!apiKey.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("apikey"), apiKey);
        }
        if (!imdbDigits.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("imdbid"), imdbDigits);
        } else {
            urlQuery.addQueryItem(QStringLiteral("q"), textQuery);
        }
    } else {
        urlQuery.addQueryItem(QStringLiteral("t"), searchMode);
        if (!apiKey.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("apikey"), apiKey);
        }
        urlQuery.addQueryItem(QStringLiteral("q"), textQuery);
        const QString catParam = torznabCatParam(query.category);
        if (!catParam.isEmpty()) {
            urlQuery.addQueryItem(QStringLiteral("cat"), catParam);
        }
    }

    if (query.maxResultsPerProvider > 0) {
        urlQuery.addQueryItem(QStringLiteral("limit"),
                              QString::number(std::clamp(query.maxResultsPerProvider, 1, 200)));
    }
    url.setQuery(urlQuery);

    const QString effectiveProviderId = !config.id.trimmed().isEmpty() ? config.id.trimmed() : id();
    const QString effectiveProviderName =
        !config.displayName.trimmed().isEmpty() ? config.displayName.trimmed() : displayName();
    const int maxResults = query.maxResultsPerProvider;

    http.get(url, buildRequestOptions(config), context,
             [effectiveProviderId, effectiveProviderName, maxResults,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(formatHttpError(effectiveProviderName, *resp)));
                     return;
                 }

                 auto parsed = parseTorznabXml(resp->body, effectiveProviderId, effectiveProviderName);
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

void TorznabProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                     QObject* context, DetailCallback callback) {
    Q_UNUSED(config)
    Q_UNUSED(http)
    Q_UNUSED(context)

    if (!callback) {
        return;
    }

    TorrentResult resolved = item;
    if (resolved.magnetUri.isEmpty() && !resolved.infoHash.isEmpty()) {
        resolved.magnetUri = buildMagnetUri(resolved.infoHash, resolved.title);
    }
    callback(std::move(resolved));
}

std::expected<QList<TorrentResult>, QString>
TorznabProvider::parseTorznabXml(const QByteArray& xml, const QString& providerId, const QString& providerName) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty XML response from Torznab"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QStringLiteral("Failed to parse Torznab XML: %1").arg(QString::fromUtf8(parseRes.description())));
    }

    if (const pugi::xml_node errNode = doc.child("error")) {
        const QString code = QString::fromUtf8(errNode.attribute("code").as_string()).trimmed();
        const QString desc = QString::fromUtf8(errNode.attribute("description").as_string()).trimmed();
        return std::unexpected(QStringLiteral("Torznab error %1: %2").arg(code, desc));
    }

    pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        channel = doc.child("channel");
    }
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid Torznab RSS XML: missing <channel>"));
    }

    const QString effectiveId =
        !providerId.trimmed().isEmpty() ? providerId.trimmed() : QString::fromLatin1(kDefaultId);
    const QString effectiveName =
        !providerName.trimmed().isEmpty() ? providerName.trimmed() : QString::fromLatin1(kDefaultDisplayName);

    QList<TorrentResult> results;

    for (pugi::xml_node item = channel.child("item"); item; item = item.next_sibling("item")) {
        const QString title = QString::fromUtf8(item.child_value("title")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        const QString link = QString::fromUtf8(item.child_value("link")).trimmed();
        const QString comments = QString::fromUtf8(item.child_value("comments")).trimmed();
        const QString guid = QString::fromUtf8(item.child_value("guid")).trimmed();
        const QString pubDateText = QString::fromUtf8(item.child_value("pubDate")).trimmed();
        const QString sizeElemText = QString::fromUtf8(item.child_value("size")).trimmed();
        const QString categoryText = QString::fromUtf8(item.child_value("category")).trimmed();

        QString magnetUri;
        QString torrentDownloadUrl;
        QString detailUrl;
        QString infoHash;
        qint64 sizeBytes = parseBytesString(sizeElemText);

        if (link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            magnetUri = link;
        } else if (!link.isEmpty()) {
            torrentDownloadUrl = link;
        }

        if (const pugi::xml_node enclosure = item.child("enclosure")) {
            const QString encUrl = QString::fromUtf8(enclosure.attribute("url").as_string()).trimmed();
            if (!encUrl.isEmpty()) {
                if (encUrl.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                    if (magnetUri.isEmpty()) {
                        magnetUri = encUrl;
                    }
                } else if (torrentDownloadUrl.isEmpty()) {
                    torrentDownloadUrl = encUrl;
                }
            }
            if (sizeBytes < 0) {
                const QString encLen = QString::fromUtf8(enclosure.attribute("length").as_string());
                sizeBytes = parseBytesString(encLen);
            }
        }

        if (!comments.isEmpty()) {
            detailUrl = comments;
        } else if (guid.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
                   guid.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
            detailUrl = guid;
        } else if (!link.isEmpty() && !link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive) &&
                   !link.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)) {
            detailUrl = link;
        }

        int seeders = -1;
        int peers = -1;
        int explicitLeechers = -1;
        QString imdbId;
        QString tmdbId;
        double rating = -1.0;
        QList<int> categoryIds;

        // Also check numeric <category> element text if present
        {
            bool ok = false;
            const int catNum = categoryText.toInt(&ok);
            if (ok && catNum > 0) {
                categoryIds.append(catNum);
            }
        }

        for (pugi::xml_node child = item.first_child(); child; child = child.next_sibling()) {
            if (!isTorznabAttrNode(child)) {
                continue;
            }
            const QString attrName = QString::fromUtf8(child.attribute("name").as_string()).trimmed().toLower();
            const QString attrValue = QString::fromUtf8(child.attribute("value").as_string()).trimmed();
            if (attrName.isEmpty() || attrValue.isEmpty()) {
                continue;
            }

            if (attrName == QLatin1String("seeders")) {
                bool ok = false;
                const int val = attrValue.toInt(&ok);
                if (ok && val >= 0) {
                    seeders = val;
                }
            } else if (attrName == QLatin1String("peers")) {
                bool ok = false;
                const int val = attrValue.toInt(&ok);
                if (ok && val >= 0) {
                    peers = val;
                }
            } else if (attrName == QLatin1String("leechers")) {
                bool ok = false;
                const int val = attrValue.toInt(&ok);
                if (ok && val >= 0) {
                    explicitLeechers = val;
                }
            } else if (attrName == QLatin1String("size")) {
                const qint64 val = parseBytesString(attrValue);
                if (val >= 0) {
                    sizeBytes = val;
                }
            } else if (attrName == QLatin1String("imdb") || attrName == QLatin1String("imdbid")) {
                const QString normalized = normalizeImdbId(attrValue);
                if (!normalized.isEmpty()) {
                    imdbId = normalized;
                }
            } else if (attrName == QLatin1String("tmdbid") || attrName == QLatin1String("tmdb")) {
                tmdbId = attrValue;
            } else if (attrName == QLatin1String("magneturl")) {
                magnetUri = attrValue;
            } else if (attrName == QLatin1String("infohash")) {
                infoHash = attrValue.toLower();
            } else if (attrName == QLatin1String("rating")) {
                bool ok = false;
                const double val = attrValue.toDouble(&ok);
                if (ok && val >= 0.0) {
                    rating = val;
                }
            } else if (attrName == QLatin1String("category")) {
                bool ok = false;
                const int catVal = attrValue.toInt(&ok);
                if (ok && catVal > 0) {
                    categoryIds.append(catVal);
                }
            }
        }

        if (infoHash.isEmpty() && !magnetUri.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUri);
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        int leechers = -1;
        if (explicitLeechers >= 0) {
            leechers = explicitLeechers;
        } else if (peers >= 0) {
            leechers = (seeders >= 0 && peers >= seeders) ? (peers - seeders) : peers;
        }

        TorrentResult result;
        if (!infoHash.isEmpty()) {
            result.id = effectiveId + QLatin1Char(':') + infoHash;
        } else if (!guid.isEmpty()) {
            result.id = effectiveId + QLatin1Char(':') + guid;
        } else if (!detailUrl.isEmpty()) {
            result.id = effectiveId + QLatin1Char(':') + detailUrl;
        } else {
            result.id = effectiveId + QLatin1Char(':') + title;
        }

        result.providerId = effectiveId;
        result.providerName = effectiveName;
        result.title = title;
        result.detailUrl = detailUrl;
        result.magnetUri = magnetUri;
        result.torrentDownloadUrl = torrentDownloadUrl;
        result.infoHash = infoHash;
        result.category = mapTorznabCategories(categoryIds, categoryText);
        result.sizeBytes = sizeBytes;
        result.seeders = seeders;
        result.leechers = leechers;
        result.uploadTime = parsePubDate(pubDateText);
        result.imdbId = imdbId;
        result.tmdbId = tmdbId;
        result.rating = rating;

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

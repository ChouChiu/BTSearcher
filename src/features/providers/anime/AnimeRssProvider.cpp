// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/AnimeRssProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>

#include <pugixml.hpp>

#include <utility>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& raw, const QString& fallback) {
    QString base = raw.trimmed();
    if (base.isEmpty()) {
        base = fallback.trimmed();
    }
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    return base;
}

QString resolveUrl(const QString& baseUrl, const QString& href) {
    QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (baseUrl.isEmpty()) {
        return trimmed;
    }
    return QUrl(baseUrl + QLatin1Char('/')).resolved(QUrl(trimmed)).toString();
}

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

QString decodeBasicHtmlEntities(QString text) {
    if (!text.contains(QLatin1Char('&'))) {
        return text;
    }
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    return text;
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? normalizeInfoHash(m.captured(1)) : QString{};
}

QString extractHexHashFromUrl(const QString& url) {
    static const QRegularExpression kHex40Re(QStringLiteral(R"((?<![0-9a-fA-F])([0-9a-fA-F]{40})(?![0-9a-fA-F]))"));
    const auto m = kHex40Re.match(url);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString extractMagnetFromText(const QString& text) {
    static const QRegularExpression kMagnetRe(QStringLiteral(R"(magnet:\?xt=urn:btih:[A-Za-z0-9]{32,40}[^"'\s<>]*)"),
                                              QRegularExpression::CaseInsensitiveOption);
    const auto m = kMagnetRe.match(text);
    if (!m.hasMatch()) {
        return {};
    }
    QString raw = m.captured(0);
    raw.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return raw;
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
    dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (!dt.isValid()) {
        return {};
    }
    if (dt.timeSpec() == Qt::LocalTime) {
        return QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
    }
    return dt.toUTC();
}

qint64 extractSizeFromText(const QString& text) {
    if (text.isEmpty()) {
        return -1;
    }
    static const QRegularExpression kPipeSizeRe(
        QStringLiteral(R"(\|\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))\s*(?:\||$))"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kPipeSizeRe.match(text); m.hasMatch()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }

    static const QRegularExpression kGenericSizeRe(
        QStringLiteral(R"((?<![0-9.])([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = kGenericSizeRe.globalMatch(text);
    while (it.hasNext()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(it.next().captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }
    return -1;
}

Category mapAnimeRssCategory(const QString& categoryText) {
    const QString trimmed = categoryText.trimmed();
    if (trimmed.isEmpty()) {
        return Category::Anime;
    }

    const QString lower = trimmed.toLower();

    if (trimmed.contains(QStringLiteral("漫畫")) || trimmed.contains(QStringLiteral("漫画")) ||
        trimmed.contains(QStringLiteral("小說")) || trimmed.contains(QStringLiteral("小说")) ||
        trimmed.contains(QStringLiteral("畫集")) || trimmed.contains(QStringLiteral("画集")) ||
        trimmed.contains(QStringLiteral("圖書")) || trimmed.contains(QStringLiteral("图书")) ||
        trimmed.contains(QStringLiteral("原版")) || lower.contains(QLatin1String("manga")) ||
        lower.contains(QLatin1String("comic")) || lower.contains(QLatin1String("book")) ||
        lower.contains(QLatin1String("novel")) || lower.contains(QLatin1String("literature"))) {
        return Category::Books;
    }

    if (trimmed.contains(QStringLiteral("音樂")) || trimmed.contains(QStringLiteral("音乐")) ||
        lower.contains(QLatin1String("music")) || lower.contains(QLatin1String("audio")) ||
        lower.contains(QLatin1String("ost"))) {
        return Category::Music;
    }

    if (trimmed.contains(QStringLiteral("遊戲")) || trimmed.contains(QStringLiteral("游戏")) ||
        lower.contains(QLatin1String("game"))) {
        return Category::Games;
    }

    if (trimmed.contains(QStringLiteral("日劇")) || trimmed.contains(QStringLiteral("日剧")) ||
        trimmed.contains(QStringLiteral("特攝")) || trimmed.contains(QStringLiteral("特摄")) ||
        trimmed.contains(QStringLiteral("真人")) || lower.contains(QLatin1String("drama")) ||
        lower.contains(QLatin1String("live action")) || lower.contains(QLatin1String("tokusatsu"))) {
        return Category::MoviesTV;
    }

    if (trimmed.contains(QStringLiteral("軟件")) || trimmed.contains(QStringLiteral("软件")) ||
        lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app"))) {
        return Category::Software;
    }

    return Category::Anime;
}

} // namespace

AnimeRssProvider::AnimeRssProvider(AnimeRssSpec spec) : m_spec(std::move(spec)) {}

AnimeRssSpec AnimeRssProvider::dmhySpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("dmhy"),
        .displayName = QStringLiteral("DMHY (动漫花园)"),
        .defaultBaseUrl = QStringLiteral("https://share.dmhy.org"),
        .searchPathTemplate = QStringLiteral("/topics/rss/rss.xml?keyword={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
    };
}

AnimeRssSpec AnimeRssProvider::acgnxSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgnx"),
        .displayName = QStringLiteral("AcgnX (末日动漫)"),
        .defaultBaseUrl = QStringLiteral("https://share.acgnx.se"),
        .searchPathTemplate = QStringLiteral("/rss.xml?keyword={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
    };
}

AnimeRssSpec AnimeRssProvider::acgnxGlobalSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgnx_global"),
        .displayName = QStringLiteral("AcgnX Global"),
        .defaultBaseUrl = QStringLiteral("https://www.acgnx.se"),
        .searchPathTemplate = QStringLiteral("/rss.xml?keyword={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
        .preferOriginalOrLatinTitle = true,
    };
}

AnimeRssSpec AnimeRssProvider::animeGardenSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("animegarden"),
        .displayName = QStringLiteral("AnimeGarden"),
        .defaultBaseUrl = QStringLiteral("https://api.animes.garden"),
        .searchPathTemplate = QStringLiteral("/feed.xml?include={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
    };
}

AnimeRssSpec AnimeRssProvider::acgRipSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgrip"),
        .displayName = QStringLiteral("ACG.RIP"),
        .defaultBaseUrl = QStringLiteral("https://acg.rip"),
        .searchPathTemplate = QStringLiteral("/.xml?term={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
    };
}

AnimeRssSpec AnimeRssProvider::kissSubSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("kisssub"),
        .displayName = QStringLiteral("KissSub (\u7231\u604b\u52a8\u6f2b)"),
        .defaultBaseUrl = QStringLiteral("https://www.kisssub.org"),
        .searchPathTemplate = QStringLiteral("/rss-{keyword}.xml"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games},
    };
}

AnimeRssSpec AnimeRssProvider::tokyoToshoSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("tokyotosho"),
        .displayName = QStringLiteral("TokyoTosho"),
        .defaultBaseUrl = QStringLiteral("https://www.tokyotosho.info"),
        .searchPathTemplate = QStringLiteral("/rss.php?terms={keyword}"),
        .categories = {Category::All, Category::Anime, Category::Books, Category::Music, Category::Games,
                       Category::Software},
        .preferOriginalOrLatinTitle = true,
    };
}

QString AnimeRssProvider::id() const {
    return m_spec.id;
}

QString AnimeRssProvider::displayName() const {
    return m_spec.displayName;
}

QString AnimeRssProvider::defaultBaseUrl() const {
    return m_spec.defaultBaseUrl;
}

QList<Category> AnimeRssProvider::supportedCategories() const {
    return m_spec.categories;
}

bool AnimeRssProvider::requiresAuth() const {
    return false;
}

QUrl AnimeRssProvider::connectivityCheckUrl(const SiteConfig& config) const {
    SearchQuery probe;
    probe.rawQuery = QStringLiteral("anime");
    probe.effectiveQuery = QStringLiteral("anime");
    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(probe, baseUrl, m_spec.searchPathTemplate);
    return url.isValid() ? url : QUrl(baseUrl);
}

QString AnimeRssProvider::selectSearchTerm(const SearchQuery& query, bool preferOriginalOrLatin) {
    if (preferOriginalOrLatin && query.metadata.has_value()) {
        QString orig = query.metadata->originalTitle.trimmed();
        if (!orig.isEmpty()) {
            return orig;
        }
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            int asciiAlnum = 0;
            for (const QChar ch : trimmed) {
                if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) ||
                    (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
                    (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
                    ++asciiAlnum;
                }
            }
            if (asciiAlnum >= 3) {
                return trimmed;
            }
        }
    }
    return query.queryText().trimmed();
}

QUrl AnimeRssProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl,
                                      const QString& searchPathTemplate, bool preferOriginalOrLatin) {
    const QString term = selectSearchTerm(query, preferOriginalOrLatin);
    if (term.isEmpty()) {
        return {};
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, {});
    if (effectiveBase.isEmpty()) {
        return {};
    }

    const QString encodedKeyword = QString::fromLatin1(QUrl::toPercentEncoding(term));
    QString path = searchPathTemplate;
    path.replace(QStringLiteral("{keyword}"), encodedKeyword);

    if (path.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        path.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return QUrl(path);
    }
    if (!path.startsWith(QLatin1Char('/'))) {
        path.prepend(QLatin1Char('/'));
    }
    return QUrl(effectiveBase + path);
}

void AnimeRssProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                              SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, baseUrl, m_spec.searchPathTemplate, m_spec.preferOriginalOrLatinTitle);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString providerId = id();
    const QString providerDisplayName = displayName();
    const int maxResults = query.maxResultsPerProvider;

    http.get(url, buildRequestOptions(config), context,
             [providerId, providerDisplayName, baseUrl, maxResults,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(formatHttpError(providerDisplayName, *resp)));
                     return;
                 }

                 auto parsed = parseRssXml(resp->body, providerId, providerDisplayName, baseUrl);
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

void AnimeRssProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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

std::expected<QList<TorrentResult>, QString> AnimeRssProvider::parseRssXml(const QByteArray& xml,
                                                                           const QString& providerId,
                                                                           const QString& providerName,
                                                                           const QString& baseUrl) {
    const QByteArray trimmedXml = xml.trimmed();
    if (trimmedXml.isEmpty()) {
        return std::unexpected(QStringLiteral("Empty RSS XML response from %1").arg(providerName));
    }

    const QByteArray lowerPrefix = trimmedXml.left(64).toLower();
    if (trimmedXml.size() <= 64 && !lowerPrefix.contains("<item") && !lowerPrefix.contains("<rss") &&
        lowerPrefix.startsWith("</channel>") && lowerPrefix.contains("</rss>")) {
        return QList<TorrentResult>{};
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(QStringLiteral("Failed to parse %1 RSS XML: %2")
                                   .arg(providerName, QString::fromUtf8(parseRes.description())));
    }

    pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        channel = doc.child("channel");
    }
    if (!channel) {
        return std::unexpected(QStringLiteral("Invalid %1 RSS XML: missing <channel>").arg(providerName));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, {});
    const QString effectiveId = !providerId.trimmed().isEmpty() ? providerId.trimmed() : QStringLiteral("anime_rss");
    const QString effectiveName =
        !providerName.trimmed().isEmpty() ? providerName.trimmed() : QStringLiteral("Anime RSS");

    QList<TorrentResult> results;

    for (pugi::xml_node item = channel.child("item"); item; item = item.next_sibling("item")) {
        const QString title = decodeBasicHtmlEntities(QString::fromUtf8(item.child_value("title")).trimmed());
        if (title.isEmpty()) {
            continue;
        }

        const QString link = QString::fromUtf8(item.child_value("link")).trimmed();
        const QString guid = QString::fromUtf8(item.child_value("guid")).trimmed();
        const QString pubDateText = QString::fromUtf8(item.child_value("pubDate")).trimmed();
        const QString categoryText = QString::fromUtf8(item.child_value("category")).trimmed();
        const QString authorText = QString::fromUtf8(item.child_value("author")).trimmed();
        const QString descriptionHtml = QString::fromUtf8(item.child_value("description")).trimmed();

        QString magnetUri;
        QString torrentDownloadUrl;
        QString detailUrl;
        QString infoHash;
        qint64 sizeBytes = -1;

        if (const pugi::xml_node enclosure = item.child("enclosure")) {
            const QString encUrl = QString::fromUtf8(enclosure.attribute("url").as_string()).trimmed();
            if (encUrl.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                magnetUri = encUrl;
            } else if (!encUrl.isEmpty()) {
                torrentDownloadUrl = resolveUrl(effectiveBase, encUrl);
            }

            const QString encLenStr = QString::fromUtf8(enclosure.attribute("length").as_string()).trimmed();
            bool ok = false;
            const qint64 encLen = encLenStr.toLongLong(&ok);
            if (ok && encLen > 1) {
                sizeBytes = encLen;
            }
        }

        if (link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            if (magnetUri.isEmpty()) {
                magnetUri = link;
            }
        } else if (link.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                   link.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive)) {
            if (torrentDownloadUrl.isEmpty()) {
                torrentDownloadUrl = resolveUrl(effectiveBase, link);
            }
        } else if (!link.isEmpty()) {
            detailUrl = resolveUrl(effectiveBase, link);
        }

        if (detailUrl.isEmpty() && (guid.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
                                    guid.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))) {
            detailUrl = guid;
        }

        if (magnetUri.isEmpty() && !descriptionHtml.isEmpty()) {
            magnetUri = extractMagnetFromText(descriptionHtml);
        }

        if (!magnetUri.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUri);
        }
        if (infoHash.isEmpty() && !torrentDownloadUrl.isEmpty()) {
            infoHash = extractHexHashFromUrl(torrentDownloadUrl);
        }
        if (infoHash.isEmpty() && !detailUrl.isEmpty()) {
            infoHash = extractHexHashFromUrl(detailUrl);
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        if (sizeBytes < 0 && !descriptionHtml.isEmpty()) {
            QString plainDesc = descriptionHtml;
            const HtmlDocument descDoc = HtmlDocument::parse(descriptionHtml);
            if (descDoc.isValid()) {
                plainDesc = descDoc.root().innerText();
            }
            sizeBytes = extractSizeFromText(plainDesc);
        }
        if (sizeBytes < 0) {
            sizeBytes = extractSizeFromText(title);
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
        result.category = mapAnimeRssCategory(categoryText);
        result.sizeBytes = sizeBytes;
        result.uploadTime = parsePubDate(pubDateText);

        if (!authorText.isEmpty()) {
            result.overview = authorText;
        }
        if (!categoryText.isEmpty()) {
            appendUniqueTag(result.extraTags, categoryText);
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/anime/AnimeRssProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>

#include <pugixml.hpp>
#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {
namespace {

qint64 extractSizeFromText(const QString& text) {
    if (text.isEmpty()) {
        return -1;
    }
    const std::string utf8 = text.toStdString();

    static const RE2 kPipeSizeRe(R"((?i)\|\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))\s*(?:\||$))");
    std::string cap;
    if (RE2::PartialMatch(utf8, kPipeSizeRe, &cap)) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(cap));
        if (bytes > 0) {
            return bytes;
        }
    }

    static const RE2 kGenericSizeRe(
        R"((?i)(?:^|[^0-9.])([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))(?:$|[^A-Za-z0-9]))");
    re2::StringPiece input(utf8);
    while (RE2::FindAndConsume(&input, kGenericSizeRe, &cap)) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(cap));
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
        return Category::TV;
    }

    if (trimmed.contains(QStringLiteral("軟件")) || trimmed.contains(QStringLiteral("软件")) ||
        lower.contains(QLatin1String("software")) || lower.contains(QLatin1String("app"))) {
        return Category::Software;
    }

    return Category::Anime;
}

} // namespace

AnimeRssProvider::AnimeRssProvider(AnimeRssSpec spec) : m_spec(std::move(spec)) {}

AnimeRssSpec AnimeRssProvider::acgnxSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgnx"),
        .displayName = QStringLiteral("AcgnX"),
        .defaultBaseUrl = QStringLiteral("https://share.acgnx.se"),
        .searchPathTemplate = QStringLiteral("/rss.xml?keyword={keyword}"),
        .categories = {Category::Anime, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::acgnxGlobalSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgnx_global"),
        .displayName = QStringLiteral("AcgnX Global"),
        .defaultBaseUrl = QStringLiteral("https://www.acgnx.se"),
        .searchPathTemplate = QStringLiteral("/rss.xml?keyword={keyword}"),
        .categories = {Category::Anime, Category::Books, Category::Music, Category::Games},
        .preferOriginalOrLatinTitle = true,
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::animeGardenSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("animegarden"),
        .displayName = QStringLiteral("AnimeGarden"),
        .defaultBaseUrl = QStringLiteral("https://api.animes.garden"),
        .searchPathTemplate = QStringLiteral("/feed.xml?include={keyword}"),
        .categories = {Category::Anime, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::acgRipSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("acgrip"),
        .displayName = QStringLiteral("ACG.RIP"),
        .defaultBaseUrl = QStringLiteral("https://acg.rip"),
        .searchPathTemplate = QStringLiteral("/.xml?term={keyword}"),
        .categories = {Category::Anime, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::kissSubSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("kisssub"),
        .displayName = QStringLiteral("KissSub"),
        .defaultBaseUrl = QStringLiteral("https://www.kisssub.org"),
        .searchPathTemplate = QStringLiteral("/rss-{keyword}.xml"),
        .categories = {Category::Anime, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::comicatSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("comicat"),
        .displayName = QStringLiteral("Comicat"),
        .defaultBaseUrl = QStringLiteral("https://comicat.org"),
        .searchPathTemplate = QStringLiteral("/rss-{keyword}.xml"),
        .categories = {Category::Anime, Category::Comics, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
    };
}

AnimeRssSpec AnimeRssProvider::mioBtSpec() {
    return AnimeRssSpec{
        .id = QStringLiteral("miobt"),
        .displayName = QStringLiteral("MioBT"),
        .defaultBaseUrl = QStringLiteral("https://www.miobt.com"),
        .searchPathTemplate = QStringLiteral("/rss-{keyword}.xml"),
        .categories = {Category::Anime, Category::Comics, Category::Books, Category::Music, Category::Games},
        .defaultEnabled = false,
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

bool AnimeRssProvider::defaultEnabled() const {
    return m_spec.defaultEnabled;
}

QList<Category> AnimeRssProvider::supportedCategories() const {
    return m_spec.categories;
}

QUrl AnimeRssProvider::connectivityCheckUrl(const SiteConfig& config) const {
    SearchQuery probe;
    probe.rawQuery = QStringLiteral("anime");
    probe.effectiveQuery = QStringLiteral("anime");
    const QString baseUrl = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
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
            if (provider_utils::hasAsciiAlnum(trimmed, 3)) {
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

    const QString effectiveBase = provider_utils::normalizeBaseUrl(baseUrl, {});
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

    const QString baseUrl = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, baseUrl, m_spec.searchPathTemplate, m_spec.preferOriginalOrLatinTitle);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString providerId = id();
    const QString providerDisplayName = displayName();
    const int maxResults = query.maxResultsPerProvider;

    http.get(url, provider_utils::buildRequestOptions(config), context,
             [providerId, providerDisplayName, baseUrl, maxResults,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(providerDisplayName, *resp)));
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

std::expected<QList<TorrentResult>, QString> AnimeRssProvider::parseRssXml(const QByteArray& xml,
                                                                           const QString& providerId,
                                                                           const QString& providerName,
                                                                           const QString& baseUrl) {
    const QByteArray trimmedXml = xml.trimmed();
    if (trimmedXml.isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty RSS XML response from %1").arg(providerName));
    }

    const QByteArray lowerPrefix = trimmedXml.left(64).toLower();
    if (trimmedXml.size() <= 64 && !lowerPrefix.contains("<item") && !lowerPrefix.contains("<rss") &&
        lowerPrefix.startsWith("</channel>") && lowerPrefix.contains("</rss>")) {
        return QList<TorrentResult>{};
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse %1 RSS XML: %2")
                                   .arg(providerName, QString::fromUtf8(parseRes.description())));
    }

    pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        channel = doc.child("channel");
    }
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid %1 RSS XML: missing <channel>")
                .arg(providerName));
    }

    const QString effectiveBase = provider_utils::normalizeBaseUrl(baseUrl, {});
    const QString effectiveId = !providerId.trimmed().isEmpty() ? providerId.trimmed() : QStringLiteral("anime_rss");
    const QString effectiveName =
        !providerName.trimmed().isEmpty() ? providerName.trimmed() : QStringLiteral("Anime RSS");

    QList<TorrentResult> results;

    for (pugi::xml_node item = channel.child("item"); item; item = item.next_sibling("item")) {
        const QString title = decodeHtmlEntities(QString::fromUtf8(item.child_value("title")).trimmed());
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
                torrentDownloadUrl = provider_utils::resolveUrl(effectiveBase, encUrl);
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
                torrentDownloadUrl = provider_utils::resolveUrl(effectiveBase, link);
            }
        } else if (!link.isEmpty()) {
            detailUrl = provider_utils::resolveUrl(effectiveBase, link);
        }

        if (detailUrl.isEmpty() && (guid.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
                                    guid.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))) {
            detailUrl = guid;
        }

        if (magnetUri.isEmpty() && !descriptionHtml.isEmpty()) {
            magnetUri = provider_utils::extractMagnetFromText(descriptionHtml);
        }

        if (!magnetUri.isEmpty()) {
            infoHash = extractInfoHashFromMagnet(magnetUri);
        }
        if (infoHash.isEmpty() && !torrentDownloadUrl.isEmpty()) {
            infoHash = provider_utils::extractHexHashFromText(torrentDownloadUrl);
        }
        if (infoHash.isEmpty() && !detailUrl.isEmpty()) {
            infoHash = provider_utils::extractHexHashFromText(detailUrl);
        }
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        if (sizeBytes < 0 && !descriptionHtml.isEmpty()) {
            const QString plainDesc = stripHtmlToPlainText(descriptionHtml);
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
        result.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDateText);

        if (!authorText.isEmpty()) {
            result.overview = authorText;
        }
        if (!categoryText.isEmpty()) {
            appendUniqueCaseInsensitive(result.extraTags, categoryText);
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

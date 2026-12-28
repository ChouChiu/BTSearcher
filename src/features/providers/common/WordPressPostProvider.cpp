// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/common/WordPressPostProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QUrl>
#include <QUrlQuery>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

qint64 extractPostSizeBytes(const QString& plainText) {
    static const RE2 kRepackSizeRe(
        R"((?i)Repack\s+Size\s*:\s*(?:from\s+)?([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kFinalSizeRe(
        R"((?i)Final\s+Size\s*:\s*(?:from\s+)?([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kGameSizeRe(R"((?i)Game\s+Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kOrigSizeRe(R"((?i)Original\s+Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kSizeRe(R"((?i)Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))");
    static const RE2 kFromSizeRe(R"((?i)\bfrom\s+([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))\b)");

    static const std::array<const RE2*, 6> kSizePatterns = {
        &kRepackSizeRe, &kFinalSizeRe, &kGameSizeRe, &kOrigSizeRe, &kSizeRe, &kFromSizeRe,
    };

    const std::string utf8 = plainText.toStdString();
    for (const RE2* re : kSizePatterns) {
        std::string cap;
        if (RE2::PartialMatch(utf8, *re, &cap)) {
            const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(QString::fromStdString(cap));
            if (bytes > 0) {
                return bytes;
            }
        }
    }
    return -1;
}

QString extractGameVersionAndDlc(const QString& title, const QString& plainContent) {
    static const RE2 kVerWithDlcRe(
        R"((?i)(((?:v|ver\.?|version\s*)\d+(?:\.\d+)+[a-z0-9._-]*|Build\s+\d+)(?:\s*(?:/|\+)\s*[^|\[\]()\r\n]+)?))");

    std::string cap;
    if (RE2::PartialMatch(title.toStdString(), kVerWithDlcRe, &cap)) {
        return QString::fromStdString(cap).simplified();
    }

    static const RE2 kDlcOnlyRe(R"((?i)(\+\s*(?:\d+\s*DLCs?|All\s+DLCs?|Bonus[^|\[\]()\r\n]*)))");
    if (RE2::PartialMatch(title.toStdString(), kDlcOnlyRe, &cap)) {
        return QString::fromStdString(cap).simplified();
    }

    if (RE2::PartialMatch(plainContent.left(600).toStdString(), kVerWithDlcRe, &cap)) {
        return QString::fromStdString(cap).simplified();
    }
    return {};
}

bool isKnownDirectHost(const QString& href) {
    static const QStringList kHosts = {
        QStringLiteral("gofile.io"),
        QStringLiteral("buzzheavier.com"),
        QStringLiteral("bzzhr.to"),
        QStringLiteral("fileditchfiles."),
        QStringLiteral("datanodes.to"),
        QStringLiteral("pixeldrain.com"),
        QStringLiteral("mega.nz"),
        QStringLiteral("mediafire.com"),
        QStringLiteral("1fichier.com"),
        QStringLiteral("qiwi.gg"),
        QStringLiteral("vikingfile.com"),
        QStringLiteral("1024terabox.com"),
        QStringLiteral("getcomics.org/dls/"),
        QStringLiteral("getcomics.info/dls/"),
        QStringLiteral("getcomics.org/dlds"),
        QStringLiteral("getcomics.info/dlds"),
    };
    const QString lower = href.toLower();
    for (const QString& host : kHosts) {
        if (lower.contains(host)) {
            return true;
        }
    }
    return lower.endsWith(QLatin1String(".cbz")) || lower.endsWith(QLatin1String(".cbr")) ||
           lower.endsWith(QLatin1String(".epub")) || lower.endsWith(QLatin1String(".pdf"));
}

QString decodeBase64MagnetFromHref(const QString& href) {
    const QUrl url(href);
    const QString encodedParam = QUrlQuery(url).queryItemValue(QStringLiteral("url"), QUrl::FullyDecoded);
    if (encodedParam.isEmpty()) {
        return {};
    }
    QString payload = encodedParam;
    if (payload.startsWith(QLatin1String("v1."))) {
        const QStringList parts = payload.split(QLatin1Char('.'));
        if (parts.size() >= 2) {
            payload = parts.at(1);
        }
    }
    QString decoded = provider_utils::decodeBase64Url(payload);
    if (decoded.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        return decoded;
    }
    return {};
}

struct ExtractedLinks {
    QString magnetUri;
    QString torrentDownloadUrl;
    QString posterUrl;
};

ExtractedLinks extractLinksFromHtml(const QString& htmlContent, const QString& baseUrl, WpLinkStrategy strategy) {
    ExtractedLinks out;
    if (htmlContent.trimmed().isEmpty()) {
        return out;
    }

    const HtmlDocument doc = HtmlDocument::parse(htmlContent);
    if (!doc.isValid()) {
        out.magnetUri = provider_utils::extractMagnetFromText(htmlContent);
        return out;
    }

    for (const HtmlNode& a : doc.select(QStringLiteral("a[href]"))) {
        const QString href = a.attr(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            continue;
        }
        if (out.magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
            out.magnetUri = href;
        } else if (out.magnetUri.isEmpty() && strategy == WpLinkStrategy::Base64MagnetOrDirect &&
                   href.contains(QLatin1String("url="), Qt::CaseInsensitive)) {
            const QString decoded = decodeBase64MagnetFromHref(href);
            if (!decoded.isEmpty()) {
                out.magnetUri = decoded;
            }
        } else if (out.torrentDownloadUrl.isEmpty() &&
                   (href.contains(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                    a.trimmedText().contains(QLatin1String(".torrent"), Qt::CaseInsensitive))) {
            out.torrentDownloadUrl = provider_utils::resolveUrl(baseUrl, href);
        } else if (out.torrentDownloadUrl.isEmpty() && strategy != WpLinkStrategy::TorrentOrMagnet &&
                   isKnownDirectHost(href)) {
            out.torrentDownloadUrl = provider_utils::resolveUrl(baseUrl, href);
        }
    }

    if (out.magnetUri.isEmpty()) {
        out.magnetUri = provider_utils::extractMagnetFromText(htmlContent);
    }

    for (const HtmlNode& img : doc.select(QStringLiteral("img[src]"))) {
        const QString src = img.attr(QStringLiteral("src")).trimmed();
        if (src.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
            src.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
            out.posterUrl = src;
            break;
        }
    }

    return out;
}

} // namespace

WordPressPostProvider::WordPressPostProvider(WordPressPostSpec spec) : m_spec(std::move(spec)) {}

WordPressPostSpec WordPressPostProvider::fitGirlSpec() {
    return {
        .id = QStringLiteral("fitgirl"),
        .displayName = QStringLiteral("FitGirl Repacks"),
        .defaultBaseUrl = QStringLiteral("https://fitgirl-repacks.site"),
        .tagLabel = QStringLiteral("FitGirl Repack"),
        .category = Category::Games,
        .linkStrategy = WpLinkStrategy::TorrentOrMagnet,
        .directDownloadDefault = false,
    };
}

WordPressPostSpec WordPressPostProvider::dodiSpec() {
    return {
        .id = QStringLiteral("dodi"),
        .displayName = QStringLiteral("DODI Repacks"),
        .defaultBaseUrl = QStringLiteral("https://dodi-repacks.site"),
        .tagLabel = QStringLiteral("DODI Repack"),
        .category = Category::Games,
        .linkStrategy = WpLinkStrategy::TorrentOrMagnet,
        .directDownloadDefault = false,
    };
}

WordPressPostSpec WordPressPostProvider::freeGogSpec() {
    return {
        .id = QStringLiteral("freegog"),
        .displayName = QStringLiteral("FreeGOGPCGames"),
        .defaultBaseUrl = QStringLiteral("https://freegogpcgames.com"),
        .tagLabel = QStringLiteral("GOG"),
        .category = Category::Games,
        .linkStrategy = WpLinkStrategy::Base64MagnetOrDirect,
        .directDownloadDefault = false,
    };
}

WordPressPostSpec WordPressPostProvider::steamRipSpec() {
    return {
        .id = QStringLiteral("steamrip"),
        .displayName = QStringLiteral("SteamRIP"),
        .defaultBaseUrl = QStringLiteral("https://steamrip.com"),
        .tagLabel = QStringLiteral("Pre-installed"),
        .category = Category::Games,
        .linkStrategy = WpLinkStrategy::DirectDownload,
        .directDownloadDefault = true,
    };
}

WordPressPostSpec WordPressPostProvider::getComicsSpec() {
    return {
        .id = QStringLiteral("getcomics"),
        .displayName = QStringLiteral("GetComics"),
        .defaultBaseUrl = QStringLiteral("https://getcomics.org"),
        .tagLabel = QStringLiteral("Comics"),
        .category = Category::Comics,
        .linkStrategy = WpLinkStrategy::DirectDownload,
        .directDownloadDefault = true,
    };
}

QString WordPressPostProvider::id() const {
    return m_spec.id;
}

QString WordPressPostProvider::displayName() const {
    return m_spec.displayName;
}

QString WordPressPostProvider::defaultBaseUrl() const {
    return m_spec.defaultBaseUrl;
}

QList<Category> WordPressPostProvider::supportedCategories() const {
    return {m_spec.category};
}

QUrl WordPressPostProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), m_spec.defaultBaseUrl);
    return QUrl(base + QStringLiteral("/wp-json/wp/v2/posts?per_page=1"));
}

void WordPressPostProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                   QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString searchTerm = query.queryText().trimmed();
    if (searchTerm.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), m_spec.defaultBaseUrl);
    QUrl url(base + QStringLiteral("/wp-json/wp/v2/posts"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("search"), searchTerm);
    q.addQueryItem(QStringLiteral("per_page"), QString::number(std::clamp(query.maxResultsPerProvider, 1, 25)));
    q.addQueryItem(QStringLiteral("_fields"), QStringLiteral("id,date_gmt,link,title,content,excerpt"));
    url.setQuery(q);

    RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    options.headers.insert("Accept", "application/json, text/plain, */*");

    const WordPressPostSpec spec = m_spec;
    http.get(url, options, context,
             [spec, base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& result) {
                 if (!result.has_value()) {
                     cb(std::unexpected(QCoreApplication::translate("btsearcher::Providers", "%1 request failed: %2")
                                            .arg(spec.displayName, result.error())));
                     return;
                 }
                 const HttpResponse& resp = *result;
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(spec.displayName, resp)));
                     return;
                 }
                 cb(parseWpPostsJson(spec, resp.body, base));
             });
}

void WordPressPostProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                           QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.magnetUri.isEmpty() || !item.torrentDownloadUrl.isEmpty() || item.detailUrl.trimmed().isEmpty()) {
        callback(item);
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), m_spec.defaultBaseUrl);
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    const WordPressPostSpec spec = m_spec;

    http.get(QUrl(item.detailUrl), options, context,
             [item, spec, base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& result) {
                 if (!result.has_value() || !result->isSuccess()) {
                     cb(item);
                     return;
                 }
                 TorrentResult updated = item;
                 const QString html = QString::fromUtf8(result->body);
                 const ExtractedLinks links = extractLinksFromHtml(html, base, spec.linkStrategy);
                 if (updated.magnetUri.isEmpty() && !links.magnetUri.isEmpty()) {
                     updated.magnetUri = links.magnetUri;
                     updated.infoHash = extractInfoHashFromMagnet(updated.magnetUri);
                     updated.isDirectDownload = false;
                 }
                 if (updated.torrentDownloadUrl.isEmpty() && !links.torrentDownloadUrl.isEmpty()) {
                     updated.torrentDownloadUrl = links.torrentDownloadUrl;
                 }
                 if (updated.posterUrl.isEmpty() && !links.posterUrl.isEmpty()) {
                     updated.posterUrl = links.posterUrl;
                 }
                 if (updated.sizeBytes < 0) {
                     const QString plain = stripHtmlToPlainText(html);
                     updated.sizeBytes = extractPostSizeBytes(plain);
                 }
                 cb(std::move(updated));
             });
}

std::expected<QList<TorrentResult>, QString>
WordPressPostProvider::parseWpPostsJson(const WordPressPostSpec& spec, const QByteArray& raw, const QString& baseUrl) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty response from %1").arg(spec.displayName));
    }

    const json root = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (root.is_discarded() || !root.is_array()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse %1 WordPress JSON")
                                   .arg(spec.displayName));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, spec.defaultBaseUrl);
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(root.size()));

    for (const auto& post : root) {
        if (!post.is_object()) {
            continue;
        }
        const QString postId = provider_utils::jsonString(post, "id");
        const QString link = provider_utils::jsonString(post, "link");

        QString titleHtml;
        if (const auto it = post.find("title"); it != post.end() && it->is_object()) {
            titleHtml = provider_utils::jsonString(*it, "rendered");
        }
        const QString title = stripHtmlToPlainText(titleHtml);
        if (title.isEmpty()) {
            continue;
        }

        QString contentHtml;
        if (const auto it = post.find("content"); it != post.end() && it->is_object()) {
            contentHtml = provider_utils::jsonString(*it, "rendered");
        }
        QString excerptHtml;
        if (const auto it = post.find("excerpt"); it != post.end() && it->is_object()) {
            excerptHtml = provider_utils::jsonString(*it, "rendered");
        }

        const QString plainContent = stripHtmlToPlainText(contentHtml);
        const QString plainExcerpt = stripHtmlToPlainText(excerptHtml);
        const ExtractedLinks links = extractLinksFromHtml(contentHtml, base, spec.linkStrategy);

        if (spec.id == QLatin1String("fitgirl") && links.magnetUri.isEmpty() && links.torrentDownloadUrl.isEmpty() &&
            title.contains(QLatin1String("Updates Digest"), Qt::CaseInsensitive)) {
            continue;
        }

        TorrentResult item;
        item.id = spec.id + QLatin1Char(':') + (!postId.isEmpty() ? postId : title);
        item.providerId = spec.id;
        item.providerName = spec.displayName;
        item.title = title;
        item.detailUrl = provider_utils::resolveUrl(base, link);
        item.magnetUri = links.magnetUri;
        item.torrentDownloadUrl = links.torrentDownloadUrl;
        item.infoHash = extractInfoHashFromMagnet(links.magnetUri);
        item.isDirectDownload = spec.directDownloadDefault && item.magnetUri.isEmpty();
        item.posterUrl = links.posterUrl;
        item.category = spec.category;
        item.sizeBytes = extractPostSizeBytes(plainContent);

        const QString dateGmt = provider_utils::jsonString(post, "date_gmt");
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(dateGmt);

        if (spec.category == Category::Games) {
            item.version = extractGameVersionAndDlc(title, plainContent);
            if (!item.version.isEmpty()) {
                item.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(item.version);
            }
        }

        item.overview = !plainExcerpt.isEmpty() ? plainExcerpt.left(400) : plainContent.left(400);
        if (!spec.tagLabel.isEmpty()) {
            appendUniqueCaseInsensitive(item.extraTags, spec.tagLabel);
        }

        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

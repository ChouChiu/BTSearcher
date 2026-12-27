// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/WordPressRepackProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

qint64 extractRepackSizeBytes(const QString& plainText) {
    static const QRegularExpression kSizePatterns[] = {
        QRegularExpression(
            QStringLiteral(R"(Repack\s+Size\s*:\s*(?:from\s+)?([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
            QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(
            QStringLiteral(R"(Final\s+Size\s*:\s*(?:from\s+)?([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
            QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(\bfrom\s+([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))\b)"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(
            QStringLiteral(R"(Original\s+Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
            QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral(R"(Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
                           QRegularExpression::CaseInsensitiveOption),
    };

    for (const auto& re : kSizePatterns) {
        if (const auto m = re.match(plainText); m.hasMatch()) {
            const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
            if (bytes > 0) {
                return bytes;
            }
        }
    }
    return -1;
}

QString extractGameVersionAndDlc(const QString& title, const QString& plainContent) {
    static const QRegularExpression kVerWithDlcRe(
        QStringLiteral(
            R"(((?:v|ver\.?|version\s*)\d+(?:\.\d+)+[a-z0-9._-]*|Build\s+\d+)(?:\s*(?:/|\+)\s*[^|\[\]()\r\n]+)?)"),
        QRegularExpression::CaseInsensitiveOption);

    if (const auto m = kVerWithDlcRe.match(title); m.hasMatch()) {
        return m.captured(0).simplified();
    }

    static const QRegularExpression kDlcOnlyRe(QStringLiteral(R"(\+\s*(\d+\s*DLCs?|All\s+DLCs?|Bonus[^|\[\]()\r\n]*))"),
                                               QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kDlcOnlyRe.match(title); m.hasMatch()) {
        return m.captured(0).simplified();
    }

    if (const auto m = kVerWithDlcRe.match(plainContent.left(600)); m.hasMatch()) {
        return m.captured(0).simplified();
    }
    return {};
}

struct ExtractedLinks {
    QString magnetUri;
    QString torrentDownloadUrl;
    QString posterUrl;
};

ExtractedLinks extractLinksFromHtml(const QString& htmlContent, const QString& baseUrl) {
    ExtractedLinks out;
    if (htmlContent.trimmed().isEmpty()) {
        return out;
    }

    const HtmlDocument doc = HtmlDocument::parse(htmlContent);
    if (!doc.isValid()) {
        out.magnetUri = provider_utils::extractMagnetFromText(htmlContent);
        return out;
    }

    for (const HtmlNode& a : doc.findByTag(QStringLiteral("a"))) {
        const QString href = a.attr(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            continue;
        }
        if (out.magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
            out.magnetUri = href;
        } else if (out.torrentDownloadUrl.isEmpty() &&
                   (href.contains(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                    a.trimmedText().contains(QLatin1String(".torrent"), Qt::CaseInsensitive))) {
            out.torrentDownloadUrl = provider_utils::resolveUrl(baseUrl, href);
        }
        if (!out.magnetUri.isEmpty() && !out.torrentDownloadUrl.isEmpty()) {
            break;
        }
    }

    if (out.magnetUri.isEmpty()) {
        out.magnetUri = provider_utils::extractMagnetFromText(htmlContent);
    }

    for (const HtmlNode& img : doc.findByTag(QStringLiteral("img"))) {
        const QString src = img.attr(QStringLiteral("src")).trimmed();
        if (!src.isEmpty() && (src.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
                               src.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))) {
            out.posterUrl = src;
            break;
        }
    }

    return out;
}

} // namespace

WordPressRepackProvider::WordPressRepackProvider(WordPressRepackSpec spec) : m_spec(std::move(spec)) {}

QString WordPressRepackProvider::id() const {
    return m_spec.id;
}

QString WordPressRepackProvider::displayName() const {
    return m_spec.displayName;
}

QString WordPressRepackProvider::defaultBaseUrl() const {
    return m_spec.defaultBaseUrl;
}

QList<Category> WordPressRepackProvider::supportedCategories() const {
    return {Category::All, Category::Games};
}

bool WordPressRepackProvider::requiresAuth() const {
    return false;
}

QUrl WordPressRepackProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), m_spec.defaultBaseUrl);
    return QUrl(base + QStringLiteral("/wp-json/wp/v2/posts?per_page=1"));
}

void WordPressRepackProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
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
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("search"), searchTerm);
    const int limit = std::clamp(query.maxResultsPerProvider > 0 ? query.maxResultsPerProvider : 20, 1, 50);
    urlQuery.addQueryItem(QStringLiteral("per_page"), QString::number(limit));
    url.setQuery(urlQuery);

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    const WordPressRepackSpec spec = m_spec;
    http.get(url, options, context,
             [spec, base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response.has_value()) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(spec.displayName, *response)));
                     return;
                 }
                 cb(parseWpPostsJson(spec, response->body, base));
             });
}

void WordPressRepackProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                             QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.magnetUri.trimmed().isEmpty() || !item.torrentDownloadUrl.trimmed().isEmpty()) {
        callback(item);
        return;
    }

    const QUrl detailUrl(item.detailUrl.trimmed());
    if (!detailUrl.isValid() || detailUrl.scheme().isEmpty()) {
        callback(item);
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), m_spec.defaultBaseUrl);
    const RequestOptions options = provider_utils::buildRequestOptions(config);

    http.get(detailUrl, options, context,
             [item, base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response.has_value() || !response->isSuccess()) {
                     cb(item);
                     return;
                 }

                 TorrentResult updated = item;
                 const QString html = QString::fromUtf8(response->body);
                 const ExtractedLinks links = extractLinksFromHtml(html, base);
                 if (updated.magnetUri.isEmpty() && !links.magnetUri.isEmpty()) {
                     updated.magnetUri = links.magnetUri;
                     updated.infoHash = provider_utils::extractInfoHashFromMagnet(updated.magnetUri);
                 }
                 if (updated.torrentDownloadUrl.isEmpty() && !links.torrentDownloadUrl.isEmpty()) {
                     updated.torrentDownloadUrl = links.torrentDownloadUrl;
                 }
                 if (updated.posterUrl.isEmpty() && !links.posterUrl.isEmpty()) {
                     updated.posterUrl = links.posterUrl;
                 }
                 ReleaseMetadataParser::enrich(updated);
                 cb(std::move(updated));
             });
}

std::expected<QList<TorrentResult>, QString> WordPressRepackProvider::parseWpPostsJson(const WordPressRepackSpec& spec,
                                                                                       const QByteArray& raw,
                                                                                       const QString& baseUrl) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from %1").arg(spec.displayName));
    }

    const json doc = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(QStringLiteral("Failed to parse %1 JSON").arg(spec.displayName));
    }
    if (!doc.is_array()) {
        return std::unexpected(QStringLiteral("Unexpected JSON payload from %1").arg(spec.displayName));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, spec.defaultBaseUrl);
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(doc.size()));

    for (const auto& post : doc) {
        if (!post.is_object()) {
            continue;
        }

        const qint64 postId = provider_utils::jsonInt64(post, "id", 0);
        QString rawTitle;
        if (post.contains("title") && post["title"].is_object()) {
            rawTitle = provider_utils::jsonString(post["title"], "rendered");
        }
        const QString title = provider_utils::htmlFragmentToPlainText(rawTitle);
        if (title.isEmpty()) {
            continue;
        }

        const QString detailUrl = provider_utils::resolveUrl(base, provider_utils::jsonString(post, "link"));
        QString contentHtml;
        if (post.contains("content") && post["content"].is_object()) {
            contentHtml = provider_utils::jsonString(post["content"], "rendered");
        }
        const QString plainContent = provider_utils::htmlFragmentToPlainText(contentHtml);

        const ExtractedLinks links = extractLinksFromHtml(contentHtml, base);

        TorrentResult item;
        item.id = spec.id + QLatin1Char(':') + (postId > 0 ? QString::number(postId) : detailUrl);
        item.providerId = spec.id;
        item.providerName = spec.displayName;
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = links.magnetUri;
        item.infoHash = provider_utils::extractInfoHashFromMagnet(links.magnetUri);
        item.torrentDownloadUrl = links.torrentDownloadUrl;
        item.posterUrl = links.posterUrl;
        item.category = Category::Games;
        item.sizeBytes = extractRepackSizeBytes(plainContent);

        QString dateGmt = provider_utils::jsonString(post, "date_gmt");
        if (dateGmt.isEmpty()) {
            dateGmt = provider_utils::jsonString(post, "date");
        }
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(dateGmt);

        const QString versionInfo = extractGameVersionAndDlc(title, plainContent);
        if (!versionInfo.isEmpty()) {
            item.version = versionInfo;
            item.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(versionInfo);
        }

        if (!plainContent.isEmpty()) {
            item.overview = plainContent.left(400);
        }

        provider_utils::appendUniqueTag(item.extraTags, spec.tagLabel);
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

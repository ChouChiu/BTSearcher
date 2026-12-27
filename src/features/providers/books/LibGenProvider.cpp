// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/LibGenProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>

#include <utility>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& raw, const QString& fallback) {
    QString base = raw.trimmed();
    if (base.isEmpty()) {
        base = fallback;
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

QString extractMd5(const QString& href) {
    static const QRegularExpression kMd5Re(QStringLiteral(R"([?&]md5=([0-9a-fA-F]{32})(?:&|$))"),
                                           QRegularExpression::CaseInsensitiveOption);
    const auto m = kMd5Re.match(href);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString extractEdition(const QString& text) {
    static const QRegularExpression kEditionRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(\d+(?:st|nd|rd|th))[\s._-]+(?:edition|ed\.?)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = kEditionRe.match(text);
    if (m.hasMatch()) {
        return m.captured(1).toLower() + QStringLiteral(" Edition");
    }
    return {};
}

QString cleanTitleFromAnchor(const HtmlNode& anchor) {
    QString title = anchor.trimmedText().simplified();
    if (title.isEmpty()) {
        return {};
    }
    // LibGen sometimes embeds trailing <font color="green"><i>ISBN...</i></font> inside the title link.
    const QList<HtmlNode> fonts = anchor.findByTag(QStringLiteral("font"));
    for (const HtmlNode& font : fonts) {
        const QString fontText = font.trimmedText().simplified();
        if (fontText.isEmpty()) {
            continue;
        }
        static const QRegularExpression kIsbnOnlyRe(QStringLiteral(R"(^[\dXx,\s-]+$)"));
        if (kIsbnOnlyRe.match(fontText).hasMatch() && title.endsWith(fontText)) {
            title.chop(fontText.size());
            title = title.trimmed();
        }
    }
    return title;
}

int parseYear(const QString& yearText) {
    static const QRegularExpression kYearRe(QStringLiteral(R"((19\d{2}|20\d{2}))"));
    const auto m = kYearRe.match(yearText);
    if (!m.hasMatch()) {
        return 0;
    }
    const int year = m.captured(1).toInt();
    return (year >= 1900 && year <= 2100) ? year : 0;
}

} // namespace

QString LibGenProvider::id() const {
    return QString::fromLatin1(kId);
}

QString LibGenProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString LibGenProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> LibGenProvider::supportedCategories() const {
    return {Category::All, Category::Books};
}

bool LibGenProvider::requiresAuth() const {
    return false;
}

bool LibGenProvider::supportsIsbnDirect() const {
    return true;
}

void LibGenProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                            SearchCallback callback) {
    if (!callback) {
        return;
    }

    QString term;
    if (query.metadata.has_value() && !query.metadata->isbn.trimmed().isEmpty()) {
        term = query.metadata->isbn.trimmed();
    } else {
        term = query.queryText().trimmed();
    }

    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    QUrl url(baseUrl + QStringLiteral("/search.php"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("req"), term);
    urlQuery.addQueryItem(QStringLiteral("res"), QStringLiteral("50"));
    urlQuery.addQueryItem(QStringLiteral("view"), QStringLiteral("simple"));
    urlQuery.addQueryItem(QStringLiteral("column"), QStringLiteral("def"));
    url.setQuery(urlQuery);

    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(url, buildRequestOptions(config), context,
             [baseUrl, maxResults, providerDisplayName,
              cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp) {
                     cb(std::unexpected(resp.error()));
                     return;
                 }
                 if (!resp->isSuccess()) {
                     cb(std::unexpected(formatHttpError(providerDisplayName, *resp)));
                     return;
                 }

                 auto parsed = parseSearchHtml(resp->body, baseUrl);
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

void LibGenProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                    QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }

    if (item.detailUrl.trimmed().isEmpty() || (!item.magnetUri.isEmpty() && !item.torrentDownloadUrl.isEmpty())) {
        callback(item);
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    http.get(QUrl(item.detailUrl), buildRequestOptions(config), context,
             [item, baseUrl, cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
                 if (!resp || !resp->isSuccess()) {
                     cb(item);
                     return;
                 }
                 cb(parseDetailHtml(resp->body, item, baseUrl));
             });
}

std::expected<QList<TorrentResult>, QString> LibGenProvider::parseSearchHtml(const QByteArray& html,
                                                                             const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from LibGen"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse LibGen HTML"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));

    QList<HtmlNode> tables;
    for (const HtmlNode& node : doc.findByClass(QStringLiteral("c"))) {
        if (node.tag() == QLatin1String("table")) {
            tables.append(node);
        }
    }
    if (tables.isEmpty()) {
        tables = doc.findByTag(QStringLiteral("table"));
    }

    QList<TorrentResult> results;
    QSet<QString> seenKeys;

    for (const HtmlNode& table : tables) {
        const QList<HtmlNode> rows = table.findByTag(QStringLiteral("tr"));
        for (qsizetype rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
            const HtmlNode& row = rows[rowIndex];
            if (row.findFirstByTag(QStringLiteral("th")).isValid()) {
                continue;
            }

            // Collect direct td children of this row (avoid nested table cells).
            QList<HtmlNode> cells;
            for (const HtmlNode& child : row.children()) {
                if (child.tag() == QLatin1String("td")) {
                    cells.append(child);
                }
            }
            if (cells.size() < 9) {
                continue;
            }

            const QString bookId = cells[0].trimmedText().simplified();
            if (rowIndex == 0 && bookId.compare(QStringLiteral("ID"), Qt::CaseInsensitive) == 0) {
                continue;
            }

            // Find the book link in column 2 (Title)
            HtmlNode bookAnchor;
            const QList<HtmlNode> titleLinks = cells[2].findByTag(QStringLiteral("a"));
            for (const HtmlNode& link : titleLinks) {
                const QString href = link.attr(QStringLiteral("href"));
                if (href.contains(QLatin1String("book/index.php?md5="), Qt::CaseInsensitive)) {
                    bookAnchor = link;
                    break;
                }
            }
            if (!bookAnchor.isValid()) {
                for (const HtmlNode& link : titleLinks) {
                    const QString href = link.attr(QStringLiteral("href"));
                    if (href.contains(QLatin1String("md5="), Qt::CaseInsensitive)) {
                        bookAnchor = link;
                        break;
                    }
                }
            }
            if (!bookAnchor.isValid()) {
                continue;
            }

            const QString bookHref = bookAnchor.attr(QStringLiteral("href")).trimmed();
            const QString md5 = extractMd5(bookHref);
            const QString title = cleanTitleFromAnchor(bookAnchor);
            if (title.isEmpty()) {
                continue;
            }

            const QString dedupKey = !md5.isEmpty() ? md5 : (bookId + QLatin1Char('|') + title);
            if (seenKeys.contains(dedupKey)) {
                continue;
            }
            seenKeys.insert(dedupKey);

            const QString author = cells[1].trimmedText().simplified();
            const QString publisher = cells[3].trimmedText().simplified();
            const QString yearText = cells[4].trimmedText().simplified();
            const QString pages = cells[5].trimmedText().simplified();
            const QString language = cells[6].trimmedText().simplified();
            const QString sizeText = cells[7].trimmedText().simplified();
            const QString extension = cells[8].trimmedText().simplified().toUpper();

            QString torrentOrMirrorUrl;
            QString magnetUri;
            for (qsizetype col = 9; col < cells.size(); ++col) {
                const QList<HtmlNode> mirrorLinks = cells[col].findByTag(QStringLiteral("a"));
                for (const HtmlNode& link : mirrorLinks) {
                    const QString href = link.attr(QStringLiteral("href")).trimmed();
                    if (href.isEmpty()) {
                        continue;
                    }
                    if (magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                        magnetUri = href;
                        continue;
                    }
                    const QString resolved = resolveUrl(effectiveBase, href);
                    if (href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                        href.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive) ||
                        href.contains(QLatin1String("repository_torrent"), Qt::CaseInsensitive)) {
                        torrentOrMirrorUrl = resolved;
                    } else if (torrentOrMirrorUrl.isEmpty() &&
                               !href.contains(QLatin1String("librarian"), Qt::CaseInsensitive)) {
                        torrentOrMirrorUrl = resolved;
                    }
                }
            }

            TorrentResult result;
            result.id = QStringLiteral("libgen:") + (!md5.isEmpty() ? md5 : bookId);
            result.providerId = QString::fromLatin1(kId);
            result.providerName = QString::fromLatin1(kDisplayName);
            result.title = title;
            result.detailUrl = resolveUrl(effectiveBase, bookHref);
            result.torrentDownloadUrl = torrentOrMirrorUrl;
            if (!magnetUri.isEmpty()) {
                result.magnetUri = magnetUri;
                result.infoHash = extractInfoHashFromMagnet(magnetUri);
            }
            result.category = Category::Books;
            result.sizeBytes = ReleaseMetadataParser::parseSizeToBytes(sizeText);

            const int year = parseYear(yearText);
            if (year > 0) {
                result.uploadTime = QDateTime(QDate(year, 1, 1), QTime(0, 0), QTimeZone::UTC);
                appendUniqueTag(result.extraTags, QString::number(year));
            }

            QStringList overviewParts;
            if (!author.isEmpty()) {
                overviewParts.append(author);
            }
            if (!publisher.isEmpty()) {
                overviewParts.append(publisher);
            }
            if (!pages.isEmpty()) {
                overviewParts.append(pages + QStringLiteral(" pp."));
            }
            if (!language.isEmpty()) {
                overviewParts.append(language);
                appendUniqueTag(result.extraTags, language);
            }
            if (!overviewParts.isEmpty()) {
                result.overview = overviewParts.join(QStringLiteral(" — "));
            }

            QStringList versionParts;
            const QString edition = extractEdition(title);
            if (!edition.isEmpty()) {
                versionParts.append(edition);
                appendUniqueTag(result.extraTags, edition);
            }
            if (!extension.isEmpty()) {
                versionParts.append(extension);
                appendUniqueTag(result.extraTags, extension);
            }
            if (!versionParts.isEmpty()) {
                result.version = versionParts.join(QLatin1Char(' '));
            }

            ReleaseMetadataParser::enrich(result);
            results.append(std::move(result));
        }
    }

    return results;
}

TorrentResult LibGenProvider::parseDetailHtml(const QByteArray& html, const TorrentResult& baseItem,
                                              const QString& baseUrl) {
    TorrentResult resolved = baseItem;
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return resolved;
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QList<HtmlNode> links = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : links) {
        const QString href = link.attr(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            continue;
        }
        if (resolved.magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            resolved.magnetUri = href;
            if (resolved.infoHash.isEmpty()) {
                resolved.infoHash = extractInfoHashFromMagnet(href);
            }
        } else if (href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                   href.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive) ||
                   href.contains(QLatin1String("repository_torrent"), Qt::CaseInsensitive)) {
            resolved.torrentDownloadUrl = resolveUrl(effectiveBase, href);
        }
    }

    ReleaseMetadataParser::enrich(resolved);
    return resolved;
}

} // namespace btsearcher

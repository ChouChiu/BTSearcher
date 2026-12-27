// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/AnnasArchiveProvider.h"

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

QString extractMd5FromHref(const QString& href) {
    static const QRegularExpression kMd5Re(QStringLiteral(R"(/md5/([0-9a-fA-F]{32})(?:[/?#]|$))"),
                                           QRegularExpression::CaseInsensitiveOption);
    const auto m = kMd5Re.match(href.trimmed());
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

bool isStructuralWrapperTag(const QString& tag) {
    return tag == QLatin1String("html") || tag == QLatin1String("body") || tag == QLatin1String("main") ||
           tag == QLatin1String("section") || tag == QLatin1String("header") || tag == QLatin1String("nav") ||
           tag == QLatin1String("footer") || tag == QLatin1String("form") || tag == QLatin1String("ul") ||
           tag == QLatin1String("ol") || tag == QLatin1String("table") || tag == QLatin1String("tbody");
}

bool containsPageChrome(const HtmlNode& node) {
    return node.findFirstByTag(QStringLiteral("form")).isValid() ||
           node.findFirstByTag(QStringLiteral("nav")).isValid() ||
           node.findFirstByTag(QStringLiteral("header")).isValid() ||
           node.findFirstByTag(QStringLiteral("footer")).isValid();
}

QSet<QString> collectDistinctMd5s(const HtmlNode& node) {
    QSet<QString> md5s;
    if (node.tag() == QLatin1String("a")) {
        const QString md5 = extractMd5FromHref(node.attr(QStringLiteral("href")));
        if (!md5.isEmpty()) {
            md5s.insert(md5);
        }
    }
    const QList<HtmlNode> links = node.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : links) {
        const QString md5 = extractMd5FromHref(link.attr(QStringLiteral("href")));
        if (!md5.isEmpty()) {
            md5s.insert(md5);
        }
    }
    return md5s;
}

struct BookCard {
    QString md5;
    HtmlNode node;
};

void collectBookCards(const HtmlNode& node, QList<BookCard>& out) {
    if (!node.isValid()) {
        return;
    }

    const QSet<QString> md5s = collectDistinctMd5s(node);
    if (md5s.isEmpty()) {
        return;
    }

    if (md5s.size() == 1) {
        const QString md5 = *md5s.cbegin();
        if (node.tag() == QLatin1String("a") && !extractMd5FromHref(node.attr(QStringLiteral("href"))).isEmpty()) {
            out.append(BookCard{md5, node});
            return;
        }

        const QList<HtmlNode> kids = node.children();
        int kidsWithMd5 = 0;
        int md5KidIndex = -1;
        bool hasNonEmptySiblingText = false;

        for (qsizetype i = 0; i < kids.size(); ++i) {
            if (!collectDistinctMd5s(kids[i]).isEmpty()) {
                ++kidsWithMd5;
                md5KidIndex = static_cast<int>(i);
            } else if (!kids[i].trimmedText().isEmpty()) {
                hasNonEmptySiblingText = true;
            }
        }

        const bool wrapper = isStructuralWrapperTag(node.tag()) || containsPageChrome(node);
        if (!wrapper && (kidsWithMd5 > 1 || (kidsWithMd5 == 1 && hasNonEmptySiblingText))) {
            out.append(BookCard{md5, node});
            return;
        }

        if (kidsWithMd5 == 1 && md5KidIndex >= 0) {
            collectBookCards(kids[md5KidIndex], out);
            return;
        }

        if (!wrapper) {
            out.append(BookCard{md5, node});
            return;
        }
    }

    const QList<HtmlNode> kids = node.children();
    for (const HtmlNode& child : kids) {
        collectBookCards(child, out);
    }
}

QString extractBookFormat(const QString& text) {
    static const QRegularExpression kFormatRe(
        QStringLiteral(R"((?<![A-Za-z0-9])(epub|pdf|azw3|djvu|mobi|fb2|cbz|cbr|m4b|audiobook)(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = kFormatRe.match(text);
    if (!m.hasMatch()) {
        return {};
    }
    const QString fmt = m.captured(1).toLower();
    if (fmt == QLatin1String("audiobook")) {
        return QStringLiteral("Audiobook");
    }
    return fmt.toUpper();
}

qint64 extractFileSize(const QString& text) {
    static const QRegularExpression kSizeRe(
        QStringLiteral(R"((?<![0-9.])(\d+(?:[.,]\d+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB|B))(?![A-Za-z0-9]))"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = kSizeRe.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }
    return -1;
}

int extractYear(const QString& text) {
    static const QRegularExpression kYearRe(QStringLiteral(R"((?<![0-9])(19\d{2}|20\d{2})(?![0-9]))"));
    int bestYear = 0;
    auto it = kYearRe.globalMatch(text);
    while (it.hasNext()) {
        const int year = it.next().captured(1).toInt();
        if (year >= 1900 && year <= 2100) {
            bestYear = year;
        }
    }
    return bestYear;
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

bool looksLikeMetadataLine(const QString& text) {
    return !extractBookFormat(text).isEmpty() || extractFileSize(text) > 0;
}

void collectLeafTextBlocks(const HtmlNode& node, QStringList& lines) {
    if (!node.isValid()) {
        return;
    }
    const QString tag = node.tag();
    if (tag == QLatin1String("img") || tag == QLatin1String("svg") || tag == QLatin1String("script") ||
        tag == QLatin1String("style")) {
        return;
    }

    const QList<HtmlNode> kids = node.children();
    bool hasBlockChild = false;
    for (const HtmlNode& child : kids) {
        const QString ctag = child.tag();
        if (ctag == QLatin1String("div") || ctag == QLatin1String("p") || ctag == QLatin1String("h1") ||
            ctag == QLatin1String("h2") || ctag == QLatin1String("h3") || ctag == QLatin1String("h4") ||
            ctag == QLatin1String("li") || ctag == QLatin1String("article") || ctag == QLatin1String("a")) {
            hasBlockChild = true;
            break;
        }
    }

    if (!hasBlockChild) {
        const QString text = node.trimmedText().simplified();
        if (!text.isEmpty() && !lines.contains(text)) {
            lines.append(text);
        }
        return;
    }

    for (const HtmlNode& child : kids) {
        collectLeafTextBlocks(child, lines);
    }
}

QString extractCardTitle(const HtmlNode& card, const QStringList& textBlocks) {
    for (const char* heading : {"h3", "h2", "h4"}) {
        const HtmlNode h = card.findFirstByTag(QString::fromLatin1(heading));
        if (h.isValid()) {
            const QString t = h.trimmedText().simplified();
            if (!t.isEmpty()) {
                return t;
            }
        }
    }

    // Check MD5 anchor elements inside the card (skipping the card itself if card is <a> wrapping multiple blocks).
    if (card.tag() != QLatin1String("a")) {
        const QList<HtmlNode> links = card.findByTag(QStringLiteral("a"));
        QString fallbackLinkText;
        for (const HtmlNode& link : links) {
            if (extractMd5FromHref(link.attr(QStringLiteral("href"))).isEmpty()) {
                continue;
            }
            const QString t = link.trimmedText().simplified();
            if (t.isEmpty()) {
                continue;
            }
            if (!looksLikeMetadataLine(t)) {
                return t;
            }
            if (fallbackLinkText.isEmpty()) {
                fallbackLinkText = t;
            }
        }
        if (!fallbackLinkText.isEmpty()) {
            return fallbackLinkText;
        }
    }

    for (const char* cls : {"font-bold", "font-semibold", "title", "text-lg"}) {
        const HtmlNode n = card.findFirstByClass(QString::fromLatin1(cls));
        if (n.isValid()) {
            const QString t = n.trimmedText().simplified();
            if (!t.isEmpty()) {
                return t;
            }
        }
    }

    for (const QString& line : textBlocks) {
        if (!looksLikeMetadataLine(line)) {
            return line;
        }
    }

    return textBlocks.isEmpty() ? card.trimmedText().simplified() : textBlocks.first();
}

} // namespace

QString AnnasArchiveProvider::id() const {
    return QString::fromLatin1(kId);
}

QString AnnasArchiveProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString AnnasArchiveProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> AnnasArchiveProvider::supportedCategories() const {
    return {Category::All, Category::Books};
}

bool AnnasArchiveProvider::requiresAuth() const {
    return false;
}

bool AnnasArchiveProvider::supportsIsbnDirect() const {
    return true;
}

void AnnasArchiveProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                  QObject* context, SearchCallback callback) {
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
    QUrl url(baseUrl + QStringLiteral("/search"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("q"), term);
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

void AnnasArchiveProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                          QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }

    if (!item.magnetUri.isEmpty() || !item.torrentDownloadUrl.isEmpty() || item.detailUrl.trimmed().isEmpty()) {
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

std::expected<QList<TorrentResult>, QString> AnnasArchiveProvider::parseSearchHtml(const QByteArray& html,
                                                                                   const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from Anna's Archive"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse Anna's Archive HTML"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));

    QList<BookCard> cards;
    collectBookCards(doc.root(), cards);

    QList<TorrentResult> results;
    QSet<QString> seenMd5s;

    for (const BookCard& card : cards) {
        if (card.md5.isEmpty() || seenMd5s.contains(card.md5)) {
            continue;
        }
        seenMd5s.insert(card.md5);

        QStringList textBlocks;
        collectLeafTextBlocks(card.node, textBlocks);

        const QString title = extractCardTitle(card.node, textBlocks);
        if (title.isEmpty()) {
            continue;
        }

        const QString fullText = textBlocks.join(QStringLiteral(" | "));
        const QString combinedForMeta = fullText.isEmpty() ? card.node.trimmedText().simplified() : fullText;

        QString format = extractBookFormat(combinedForMeta);
        if (format.isEmpty()) {
            format = extractBookFormat(title);
        }

        const qint64 sizeBytes = extractFileSize(combinedForMeta);

        int year = 0;
        QStringList overviewParts;
        for (const QString& block : textBlocks) {
            if (block.compare(title, Qt::CaseInsensitive) == 0) {
                continue;
            }
            if (year == 0) {
                year = extractYear(block);
            }
            if (!looksLikeMetadataLine(block)) {
                overviewParts.append(block);
            }
        }
        if (year == 0) {
            year = extractYear(title);
        }

        // Also check explicit author/italic elements if overviewParts is empty
        if (overviewParts.isEmpty()) {
            const HtmlNode italicNode = card.node.findFirstByClass(QStringLiteral("italic"));
            if (italicNode.isValid()) {
                const QString author = italicNode.trimmedText().simplified();
                if (!author.isEmpty() && author.compare(title, Qt::CaseInsensitive) != 0) {
                    overviewParts.append(author);
                }
            }
        }

        TorrentResult result;
        result.id = QStringLiteral("annas_archive:") + card.md5;
        result.providerId = QString::fromLatin1(kId);
        result.providerName = QString::fromLatin1(kDisplayName);
        result.title = title;
        result.detailUrl = resolveUrl(effectiveBase, QStringLiteral("/md5/") + card.md5);
        result.category = Category::Books;
        result.sizeBytes = sizeBytes;

        if (year > 0) {
            result.uploadTime = QDateTime(QDate(year, 1, 1), QTime(0, 0), QTimeZone::UTC);
            appendUniqueTag(result.extraTags, QString::number(year));
        }

        if (!overviewParts.isEmpty()) {
            result.overview = overviewParts.join(QStringLiteral(" — "));
        }

        QString edition = extractEdition(title);
        if (edition.isEmpty()) {
            edition = extractEdition(combinedForMeta);
        }

        QStringList versionParts;
        if (!edition.isEmpty()) {
            versionParts.append(edition);
            appendUniqueTag(result.extraTags, edition);
        }
        if (!format.isEmpty()) {
            versionParts.append(format);
            appendUniqueTag(result.extraTags, format);
        }
        if (!versionParts.isEmpty()) {
            result.version = versionParts.join(QLatin1Char(' '));
        }

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

TorrentResult AnnasArchiveProvider::parseDetailHtml(const QByteArray& html, const TorrentResult& baseItem,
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
        } else if (resolved.torrentDownloadUrl.isEmpty() &&
                   (href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive) ||
                    href.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive))) {
            resolved.torrentDownloadUrl = resolveUrl(effectiveBase, href);
        }
    }

    ReleaseMetadataParser::enrich(resolved);
    return resolved;
}

} // namespace btsearcher

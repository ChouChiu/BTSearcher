// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/software/LinuxTrackerProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {
namespace {

int parsePeerCell(const HtmlNode& cell) {
    if (!cell.isValid()) {
        return -1;
    }
    int total = -1;
    if (const HtmlNode strong = cell.findFirstByTag(QStringLiteral("strong")); strong.isValid()) {
        bool ok = false;
        const int val = strong.trimmedText().toInt(&ok);
        if (ok && val >= 0) {
            total = val;
        }
    }
    if (const HtmlNode small = cell.findFirstByTag(QStringLiteral("small")); small.isValid()) {
        static const RE2 kExtRe(R"(\+(\d+))");
        std::string cap;
        if (RE2::PartialMatch(small.trimmedText().toStdString(), kExtRe, &cap)) {
            const int ext = QString::fromStdString(cap).toInt();
            if (ext >= 0) {
                total = (total >= 0 ? total : 0) + ext;
            }
        }
    }
    if (total < 0) {
        bool ok = false;
        const int fallback = cell.trimmedText().simplified().toInt(&ok);
        if (ok && fallback >= 0) {
            total = fallback;
        }
    }
    return total;
}

QDateTime parseAddedDate(const QString& text) {
    const QString cleaned = text.trimmed().simplified();
    if (cleaned.isEmpty()) {
        return {};
    }
    const QLocale cLocale = QLocale::c();
    QDate date = cLocale.toDate(cleaned, QStringLiteral("MMM d, yyyy"));
    if (!date.isValid()) {
        date = cLocale.toDate(cleaned, QStringLiteral("MMM dd, yyyy"));
    }
    if (!date.isValid()) {
        date = QDate::fromString(cleaned, Qt::ISODate);
    }
    if (!date.isValid()) {
        return {};
    }
    return QDateTime(date, QTime(0, 0), QTimeZone(0));
}

} // namespace

QString LinuxTrackerProvider::id() const {
    return QString::fromLatin1(kId);
}

QString LinuxTrackerProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString LinuxTrackerProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> LinuxTrackerProvider::supportedCategories() const {
    return {Category::Software};
}

QUrl LinuxTrackerProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/torrents/?q=ubuntu"));
}

QUrl LinuxTrackerProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = provider_utils::selectAsciiSearchTerm(query, 2);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/torrents/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), term);
    url.setQuery(q);
    return url;
}

void LinuxTrackerProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http,
                                  QObject* context, SearchCallback callback) {
    if (!callback) {
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid() || url.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const int maxResults = query.maxResultsPerProvider;
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));

    http.get(url, options, context,
             [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchHtml(response->body, base);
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

std::expected<QList<TorrentResult>, QString> LinuxTrackerProvider::parseSearchHtml(const QByteArray& html,
                                                                                   const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from LinuxTracker"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse LinuxTracker HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    QList<HtmlNode> rows = doc.select(QStringLiteral("table.torrent-table tbody tr"));
    if (rows.isEmpty()) {
        rows = doc.findByTag(QStringLiteral("tr"));
    }

    for (const HtmlNode& row : rows) {
        HtmlNode nameLink = row.findFirstByClass(QStringLiteral("torrent-name"));
        if (!nameLink.isValid()) {
            for (const HtmlNode& a : row.findByTag(QStringLiteral("a"))) {
                const QString href = a.attr(QStringLiteral("href")).trimmed();
                if (!provider_utils::extractHexHashFromText(href).isEmpty()) {
                    nameLink = a;
                    break;
                }
            }
        }
        if (!nameLink.isValid()) {
            continue;
        }

        const QString title = nameLink.trimmedText().simplified();
        const QString href = nameLink.attr(QStringLiteral("href")).trimmed();
        const QString infoHash = provider_utils::extractHexHashFromText(href);
        if (title.isEmpty() || infoHash.isEmpty()) {
            continue;
        }

        const QString detailUrl = provider_utils::resolveUrl(base, href);
        QString torrentDownloadUrl = detailUrl;
        if (!torrentDownloadUrl.endsWith(QLatin1Char('/'))) {
            torrentDownloadUrl += QLatin1Char('/');
        }
        torrentDownloadUrl += QStringLiteral("download/");

        const QList<HtmlNode> cells = row.findByTag(QStringLiteral("td"));
        QString distroTag;
        if (const HtmlNode badge = row.findFirstByClass(QStringLiteral("category-badge")); badge.isValid()) {
            distroTag = badge.trimmedText().simplified();
        }

        QDateTime uploadTime;
        qint64 sizeBytes = -1;
        int seeders = -1;
        int leechers = -1;

        if (cells.size() >= 6) {
            uploadTime = parseAddedDate(cells.at(2).trimmedText());
            sizeBytes = ReleaseMetadataParser::parseSizeToBytes(cells.at(3).trimmedText().simplified());
            seeders = parsePeerCell(cells.at(4));
            leechers = parsePeerCell(cells.at(5));
        } else {
            if (const HtmlNode seedsCell = row.findFirstByClass(QStringLiteral("seeds")); seedsCell.isValid()) {
                seeders = parsePeerCell(seedsCell);
            }
            if (const HtmlNode leechesCell = row.findFirstByClass(QStringLiteral("leeches")); leechesCell.isValid()) {
                leechers = parsePeerCell(leechesCell);
            }
        }

        TorrentResult item;
        item.id = QStringLiteral("linuxtracker:") + infoHash;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.infoHash = infoHash;
        item.magnetUri = buildMagnetUri(infoHash, title);
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.category = Category::Software;
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;

        appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("Linux"));
        if (!distroTag.isEmpty()) {
            appendUniqueCaseInsensitive(item.extraTags, distroTag);
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

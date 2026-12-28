// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/music/NnmClubProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMutexLocker>
#include <QStringEncoder>
#include <QTimeZone>

#include <re2/re2.h>

#include <string>
#include <utility>

namespace btsearcher {
namespace {

bool hasLatinOrCyrillic(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        if ((u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') ||
            (u >= 0x0400 && u <= 0x04FF)) {
            ++count;
            if (count >= 2) {
                return true;
            }
        }
    }
    return false;
}

QString selectSearchTerm(const SearchQuery& query) {
    QString primary = query.queryText().trimmed();
    if (hasLatinOrCyrillic(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        QString orig = query.metadata->originalTitle.trimmed();
        if (hasLatinOrCyrillic(orig)) {
            return orig;
        }
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            if (hasLatinOrCyrillic(trimmed)) {
                return trimmed;
            }
        }
    }
    return {};
}

QByteArray encodeCp1251QueryValue(const QString& term) {
    QStringEncoder encoder("windows-1251");
    const QByteArray bytes = encoder.isValid() ? QByteArray(encoder.encode(term)) : term.toUtf8();
    return bytes.toPercentEncoding();
}

Category mapNnmForumCategory(const QString& forumName, const QString& title) {
    const QString lower = (forumName + QLatin1Char(' ') + title).toLower();
    if (lower.contains(QStringLiteral("музык")) || lower.contains(QLatin1String("flac")) ||
        lower.contains(QLatin1String("lossless")) || lower.contains(QLatin1String("vinyl")) ||
        lower.contains(QLatin1String("mp3")) || lower.contains(QLatin1String("metal")) ||
        lower.contains(QLatin1String("rock")) || lower.contains(QLatin1String("jazz")) ||
        lower.contains(QLatin1String("classical")) || lower.contains(QLatin1String("soundtrack"))) {
        return Category::Music;
    }
    if (lower.contains(QStringLiteral("игр")) || lower.contains(QLatin1String("repack")) ||
        lower.contains(QLatin1String("gog")) || lower.contains(QLatin1String("ps4")) ||
        lower.contains(QLatin1String("ps5")) || lower.contains(QLatin1String("nintendo"))) {
        return Category::Games;
    }
    if (lower.contains(QStringLiteral("книг")) || lower.contains(QStringLiteral("журнал")) ||
        lower.contains(QStringLiteral("аудиокниг")) || lower.contains(QLatin1String("epub")) ||
        lower.contains(QLatin1String("fb2")) || lower.contains(QLatin1String("pdf"))) {
        return Category::Books;
    }
    if (lower.contains(QStringLiteral("программ")) || lower.contains(QStringLiteral("софт")) ||
        lower.contains(QLatin1String("windows")) || lower.contains(QLatin1String("linux")) ||
        lower.contains(QLatin1String("macos")) || lower.contains(QLatin1String("android"))) {
        return Category::Software;
    }
    if (lower.contains(QStringLiteral("аниме")) || lower.contains(QLatin1String("anime"))) {
        return Category::Anime;
    }
    if (lower.contains(QStringLiteral("кино")) || lower.contains(QStringLiteral("фильм")) ||
        lower.contains(QStringLiteral("сериал")) || lower.contains(QLatin1String("bluray")) ||
        lower.contains(QLatin1String("bdrip")) || lower.contains(QLatin1String("web-dl")) ||
        lower.contains(QLatin1String("1080p")) || lower.contains(QLatin1String("2160p"))) {
        return Category::Movies;
    }
    return Category::Other;
}

int parseIntCell(const HtmlNode& node) {
    if (!node.isValid()) {
        return -1;
    }
    static const RE2 kDigitsRe(R"((\d+))");
    std::string cap;
    if (RE2::PartialMatch(node.trimmedText().toStdString(), kDigitsRe, &cap)) {
        return QString::fromStdString(cap).toInt();
    }
    return -1;
}

} // namespace

NnmClubProvider::NnmClubProvider() : m_detailCache(std::make_shared<DetailCache>()) {}

QString NnmClubProvider::id() const {
    return QString::fromLatin1(kId);
}

QString NnmClubProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString NnmClubProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> NnmClubProvider::supportedCategories() const {
    return {
        Category::All, Category::Music, Category::Games,    Category::Movies,
        Category::TV,  Category::Books, Category::Software,
    };
}

QUrl NnmClubProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/forum/tracker.php?nm=flac"));
}

QUrl NnmClubProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QByteArray encoded = encodeCp1251QueryValue(term);
    return QUrl::fromEncoded(base.toUtf8() + "/forum/tracker.php?nm=" + encoded);
}

void NnmClubProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                             SearchCallback callback) {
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
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QStringLiteral("/forum/"));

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

void NnmClubProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                     QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }
    if (!item.magnetUri.trimmed().isEmpty()) {
        callback(item);
        return;
    }
    const QString detailUrl = item.detailUrl.trimmed();
    const QUrl parsedUrl(detailUrl);
    if (!parsedUrl.isValid() || parsedUrl.scheme().isEmpty()) {
        callback(item);
        return;
    }

    {
        QMutexLocker lock(&m_detailCache->mutex);
        const auto it = m_detailCache->byDetailUrl.constFind(detailUrl);
        if (it != m_detailCache->byDetailUrl.cend()) {
            TorrentResult merged = item;
            if (merged.magnetUri.isEmpty()) {
                merged.magnetUri = it->magnetUri;
            }
            if (merged.infoHash.isEmpty()) {
                merged.infoHash = it->infoHash;
            }
            callback(std::move(merged));
            return;
        }
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QStringLiteral("/forum/"));
    auto cache = m_detailCache;

    http.get(parsedUrl, options, context,
             [item, detailUrl, cache = std::move(cache),
              cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response || !response->isSuccess()) {
                     cb(item);
                     return;
                 }
                 auto resolved = parseDetailHtml(item, response->body);
                 if (resolved) {
                     if (!resolved->magnetUri.isEmpty()) {
                         QMutexLocker lock(&cache->mutex);
                         cache->byDetailUrl.insert(detailUrl, *resolved);
                     }
                     cb(std::move(*resolved));
                 } else {
                     cb(item);
                 }
             });
}

std::expected<QList<TorrentResult>, QString> NnmClubProvider::parseSearchHtml(const QByteArray& rawHtml,
                                                                              const QString& baseUrl) {
    if (rawHtml.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from NNM-Club"));
    }

    const QString decoded = provider_utils::decodeWindows1251OrUtf8(rawHtml);
    const HtmlDocument doc = HtmlDocument::parse(decoded);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse NNM-Club HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString forumBase = base + QStringLiteral("/forum");
    static const RE2 kTopicIdRe(R"(viewtopic\.php\?t=(\d+))");

    QList<TorrentResult> results;
    const QList<HtmlNode> rows = doc.select(QStringLiteral("tr.prow1, tr.prow2"));

    for (const HtmlNode& row : rows) {
        QString topicHref;
        QString title;
        QString forumName;

        for (const HtmlNode& a : row.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (topicHref.isEmpty() && href.contains(QLatin1String("viewtopic.php?t="), Qt::CaseInsensitive)) {
                topicHref = href;
                title = decodeHtmlEntities(a.trimmedText().simplified());
            } else if (forumName.isEmpty() && href.contains(QLatin1String("tracker.php?f="), Qt::CaseInsensitive)) {
                forumName = a.trimmedText().simplified();
            }
        }
        if (title.isEmpty() || topicHref.isEmpty()) {
            continue;
        }

        std::string topicIdCap;
        QString topicId;
        if (RE2::PartialMatch(topicHref.toStdString(), kTopicIdRe, &topicIdCap)) {
            topicId = QString::fromStdString(topicIdCap);
        }

        const QString detailUrl = provider_utils::resolveUrl(forumBase, topicHref);

        qint64 sizeBytes = -1;
        QDateTime uploadTime;
        const QList<HtmlNode> cells = row.findByTag(QStringLiteral("td"));
        for (const HtmlNode& cell : cells) {
            const HtmlNode uNode = cell.findFirstByTag(QStringLiteral("u"));
            if (!uNode.isValid()) {
                continue;
            }
            bool ok = false;
            const qint64 num = uNode.trimmedText().toLongLong(&ok);
            const QString cellText = cell.trimmedText().simplified();
            if (sizeBytes < 0 && (cellText.contains(QLatin1String("GB"), Qt::CaseInsensitive) ||
                                  cellText.contains(QLatin1String("MB"), Qt::CaseInsensitive) ||
                                  cellText.contains(QLatin1String("KB"), Qt::CaseInsensitive) ||
                                  cellText.contains(QLatin1String("TB"), Qt::CaseInsensitive))) {
                sizeBytes = (ok && num > 0) ? num : ReleaseMetadataParser::parseSizeToBytes(cellText);
            } else if (!uploadTime.isValid() && ok && num > 1000000000LL) {
                uploadTime = QDateTime::fromSecsSinceEpoch(num, QTimeZone(0));
            }
        }

        const int seeders = parseIntCell(row.findFirstByClass(QStringLiteral("seedmed")));
        const int leechers = parseIntCell(row.findFirstByClass(QStringLiteral("leechmed")));

        TorrentResult item;
        item.id = QStringLiteral("nnmclub:") + (!topicId.isEmpty() ? topicId : detailUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.category = mapNnmForumCategory(forumName, title);
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;

        if (!forumName.isEmpty()) {
            appendUniqueCaseInsensitive(item.extraTags, forumName);
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString> NnmClubProvider::parseDetailHtml(const TorrentResult& baseItem,
                                                                       const QByteArray& rawHtml) {
    TorrentResult updated = baseItem;
    if (rawHtml.trimmed().isEmpty()) {
        return updated;
    }

    const QString decoded = provider_utils::decodeWindows1251OrUtf8(rawHtml);
    const HtmlDocument doc = HtmlDocument::parse(decoded);
    if (doc.isValid()) {
        for (const HtmlNode& a : doc.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                updated.magnetUri = decodeHtmlEntities(href);
                updated.infoHash = extractInfoHashFromMagnet(updated.magnetUri);
                break;
            }
        }
    }

    if (updated.magnetUri.isEmpty()) {
        const QString magnet = provider_utils::extractMagnetFromText(decoded);
        if (!magnet.isEmpty()) {
            updated.magnetUri = magnet;
            updated.infoHash = extractInfoHashFromMagnet(magnet);
        }
    }

    ReleaseMetadataParser::enrich(updated);
    return updated;
}

} // namespace btsearcher

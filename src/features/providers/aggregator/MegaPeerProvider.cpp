// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/MegaPeerProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QMutexLocker>
#include <QStringEncoder>
#include <QTime>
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

QDateTime parseMegaPeerDate(const QString& rawText) {
    QString normalized = rawText;
    normalized.replace(QChar(0x00A0), QLatin1Char(' '));
    const QStringList parts = normalized.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.size() < 3) {
        return {};
    }
    bool dayOk = false;
    bool yearOk = false;
    const int day = parts.at(0).toInt(&dayOk);
    int year = parts.at(2).toInt(&yearOk);
    if (!dayOk || !yearOk) {
        return {};
    }
    if (year < 100) {
        year += 2000;
    }

    static const QHash<QString, int> kMonths = {
        {QStringLiteral("янв"), 1},  {QStringLiteral("фев"), 2},  {QStringLiteral("мар"), 3},
        {QStringLiteral("апр"), 4},  {QStringLiteral("май"), 5},  {QStringLiteral("мая"), 5},
        {QStringLiteral("июн"), 6},  {QStringLiteral("июл"), 7},  {QStringLiteral("авг"), 8},
        {QStringLiteral("сен"), 9},  {QStringLiteral("окт"), 10}, {QStringLiteral("ноя"), 11},
        {QStringLiteral("дек"), 12}, {QStringLiteral("jan"), 1},  {QStringLiteral("feb"), 2},
        {QStringLiteral("mar"), 3},  {QStringLiteral("apr"), 4},  {QStringLiteral("may"), 5},
        {QStringLiteral("jun"), 6},  {QStringLiteral("jul"), 7},  {QStringLiteral("aug"), 8},
        {QStringLiteral("sep"), 9},  {QStringLiteral("oct"), 10}, {QStringLiteral("nov"), 11},
        {QStringLiteral("dec"), 12},
    };
    const int month = kMonths.value(parts.at(1).toLower().left(3), 0);
    if (month == 0) {
        return {};
    }
    const QDate date(year, month, day);
    return date.isValid() ? QDateTime(date, QTime(0, 0), QTimeZone(0)) : QDateTime{};
}

Category inferMegaPeerCategory(const QString& title) {
    const QString lower = title.toLower();
    if (lower.contains(QLatin1String("repack")) || lower.contains(QLatin1String(" pc")) ||
        lower.contains(QLatin1String("[pc]")) || lower.contains(QLatin1String("gog")) ||
        lower.contains(QLatin1String("codex")) || lower.contains(QLatin1String("fitgirl"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("flac")) || lower.contains(QLatin1String("mp3")) ||
        lower.contains(QLatin1String("lossless")) || lower.contains(QLatin1String("discography"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("epub")) || lower.contains(QLatin1String("fb2")) ||
        lower.contains(QLatin1String("pdf")) || lower.contains(QStringLiteral("аудиокниг"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("windows")) || lower.contains(QLatin1String("linux")) ||
        lower.contains(QLatin1String("portable")) || lower.contains(QLatin1String("x64"))) {
        return Category::Software;
    }
    if (lower.contains(QLatin1String("hdrip")) || lower.contains(QLatin1String("bdrip")) ||
        lower.contains(QLatin1String("web-dl")) || lower.contains(QLatin1String("bluray")) ||
        lower.contains(QLatin1String("1080p")) || lower.contains(QLatin1String("2160p")) ||
        lower.contains(QLatin1String("720p"))) {
        return Category::Movies;
    }
    return Category::Other;
}

int parseDigits(const QString& text) {
    static const RE2 kDigitsRe(R"((\d+))");
    std::string cap;
    if (RE2::PartialMatch(text.toStdString(), kDigitsRe, &cap)) {
        return QString::fromStdString(cap).toInt();
    }
    return -1;
}

} // namespace

MegaPeerProvider::MegaPeerProvider() : m_detailCache(std::make_shared<DetailCache>()) {}

QString MegaPeerProvider::id() const {
    return QString::fromLatin1(kId);
}

QString MegaPeerProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString MegaPeerProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> MegaPeerProvider::supportedCategories() const {
    return {
        Category::All, Category::Games, Category::Music,    Category::Movies,
        Category::TV,  Category::Books, Category::Software,
    };
}

QUrl MegaPeerProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/browse.php?search=dune"));
}

QUrl MegaPeerProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QByteArray encoded = encodeCp1251QueryValue(term);
    return QUrl::fromEncoded(base.toUtf8() + "/browse.php?search=" + encoded);
}

void MegaPeerProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));

    http.get(url, options, context,
             [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (response->statusCode == 404) {
                     cb(QList<TorrentResult>{});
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

void MegaPeerProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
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
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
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

std::expected<QList<TorrentResult>, QString> MegaPeerProvider::parseSearchHtml(const QByteArray& rawHtml,
                                                                               const QString& baseUrl) {
    if (rawHtml.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from MegaPeer"));
    }

    const QString decoded = provider_utils::decodeWindows1251OrUtf8(rawHtml);
    const HtmlDocument doc = HtmlDocument::parse(decoded);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse MegaPeer HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kTorrentIdRe(R"(/(?:download|torrent)/(\d+))");

    QList<TorrentResult> results;
    QList<HtmlNode> rows = doc.findByClass(QStringLiteral("table_fon"));
    if (rows.isEmpty()) {
        rows = doc.findByTag(QStringLiteral("tr"));
    }

    for (const HtmlNode& row : rows) {
        const QList<HtmlNode> cells = row.findByTag(QStringLiteral("td"));
        if (cells.size() < 4) {
            continue;
        }

        QString torrentDownloadUrl;
        QString detailUrl;
        QString title;
        QString torrentId;

        for (const HtmlNode& a : row.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (torrentDownloadUrl.isEmpty() && href.contains(QLatin1String("/download/"), Qt::CaseInsensitive)) {
                torrentDownloadUrl = provider_utils::resolveUrl(base, href);
                std::string idCap;
                if (torrentId.isEmpty() && RE2::PartialMatch(href.toStdString(), kTorrentIdRe, &idCap)) {
                    torrentId = QString::fromStdString(idCap);
                }
            } else if (title.isEmpty() && (a.hasClass(QStringLiteral("url")) ||
                                           href.contains(QLatin1String("/torrent/"), Qt::CaseInsensitive))) {
                title = decodeHtmlEntities(a.trimmedText().simplified());
                detailUrl = provider_utils::resolveUrl(base, href);
                std::string idCap;
                if (torrentId.isEmpty() && RE2::PartialMatch(href.toStdString(), kTorrentIdRe, &idCap)) {
                    torrentId = QString::fromStdString(idCap);
                }
            }
        }
        if (title.isEmpty()) {
            continue;
        }

        const QDateTime uploadTime = parseMegaPeerDate(cells.at(0).trimmedText());

        qint64 sizeBytes = -1;
        for (qsizetype i = 2; i < cells.size(); ++i) {
            const qint64 parsed = ReleaseMetadataParser::parseSizeToBytes(cells.at(i).trimmedText().simplified());
            if (parsed > 0) {
                sizeBytes = parsed;
                break;
            }
        }

        int seeders = -1;
        int leechers = -1;
        const HtmlNode& peerCell = cells.last();
        const QList<HtmlNode> fonts = peerCell.findByTag(QStringLiteral("font"));
        if (!fonts.isEmpty()) {
            seeders = parseDigits(fonts.at(0).trimmedText());
        }
        if (fonts.size() >= 2) {
            leechers = parseDigits(fonts.at(1).trimmedText());
        }

        TorrentResult item;
        item.id = QStringLiteral("megapeer:") + (!torrentId.isEmpty() ? torrentId : detailUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.category = inferMegaPeerCategory(title);
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

std::expected<TorrentResult, QString> MegaPeerProvider::parseDetailHtml(const TorrentResult& baseItem,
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

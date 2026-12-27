// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/aggregator/RuTorProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QTimeZone>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

bool hasLatinOrCyrillicChars(const QString& text) {
    int count = 0;
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        const bool isAsciiAlnum = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9');
        const bool isCyrillic = (u >= 0x0400 && u <= 0x04FF);
        if (isAsciiAlnum || isCyrillic) {
            ++count;
        }
    }
    return count >= 2;
}

int rutorCategoryCode(Category cat) {
    switch (cat) {
    case Category::Music:
        return 2;
    case Category::Games:
        return 8;
    case Category::Software:
        return 9;
    case Category::Anime:
        return 10;
    case Category::Books:
        return 11;
    case Category::All:
    case Category::MoviesTV:
    case Category::Other:
        return 0;
    }
    return 0;
}

QDateTime parseRuTorDate(const QString& rawText) {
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
    if (!date.isValid()) {
        return {};
    }
    return QDateTime(date, QTime(0, 0), QTimeZone::UTC);
}

int parseDigits(const QString& text) {
    static const RE2 kDigitsRe(R"((\d+))");
    std::string cap;
    if (RE2::PartialMatch(text.toStdString(), kDigitsRe, &cap)) {
        return QString::fromStdString(cap).toInt();
    }
    return -1;
}

Category inferRuTorCategory(const QString& title, Category hintCategory) {
    if (hintCategory != Category::All && hintCategory != Category::Other) {
        return hintCategory;
    }
    const QString lower = title.toLower();
    if (lower.contains(QLatin1String("flac")) || lower.contains(QLatin1String("mp3")) ||
        lower.contains(QLatin1String("discography")) || lower.contains(QLatin1String("lossless"))) {
        return Category::Music;
    }
    if (lower.contains(QLatin1String("repack")) || lower.contains(QLatin1String("[pc]")) ||
        lower.contains(QLatin1String("gog")) || lower.contains(QLatin1String("codex"))) {
        return Category::Games;
    }
    if (lower.contains(QLatin1String("pdf")) || lower.contains(QLatin1String("epub")) ||
        lower.contains(QLatin1String("fb2")) || lower.contains(QLatin1String("audiobook"))) {
        return Category::Books;
    }
    if (lower.contains(QLatin1String("1080p")) || lower.contains(QLatin1String("2160p")) ||
        lower.contains(QLatin1String("720p")) || lower.contains(QLatin1String("bdrip")) ||
        lower.contains(QLatin1String("web-dl")) || lower.contains(QLatin1String("bluray"))) {
        return Category::MoviesTV;
    }
    return Category::Other;
}

} // namespace

QString RuTorProvider::id() const {
    return QString::fromLatin1(kId);
}

QString RuTorProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString RuTorProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> RuTorProvider::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Anime,    Category::Books,
        Category::Games, Category::Music,    Category::Software,
    };
}

bool RuTorProvider::requiresAuth() const {
    return false;
}

QUrl RuTorProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/search/0/0/000/0/matrix"));
}

QString RuTorProvider::selectSearchTerm(const SearchQuery& query) {
    QString primary = query.queryText().trimmed();
    if (hasLatinOrCyrillicChars(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        QString orig = query.metadata->originalTitle.trimmed();
        if (hasLatinOrCyrillicChars(orig)) {
            return orig;
        }
        for (const QString& alias : query.metadata->searchAliases) {
            QString trimmed = alias.trimmed();
            if (hasLatinOrCyrillicChars(trimmed)) {
                return trimmed;
            }
        }
    }
    return {};
}

QUrl RuTorProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = selectSearchTerm(query);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(term));
    const int catCode = rutorCategoryCode(query.category);
    return QUrl(QStringLiteral("%1/search/0/%2/000/0/%3").arg(base).arg(catCode).arg(encoded));
}

void RuTorProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    const Category hintCategory = query.category;
    const RequestOptions options = provider_utils::buildRequestOptions(config);

    http.get(url, options, context,
             [base, maxResults, hintCategory,
              cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto parsed = parseSearchHtml(response->body, base, hintCategory);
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

void RuTorProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                   QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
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
RuTorProvider::parseSearchHtml(const QByteArray& html, const QString& baseUrl, Category hintCategory) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty HTML response from RuTor"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse RuTor HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    const QList<HtmlNode> rows = doc.findByTag(QStringLiteral("tr"));
    for (const HtmlNode& row : rows) {
        if (!row.hasClass(QStringLiteral("gai")) && !row.hasClass(QStringLiteral("tum"))) {
            continue;
        }
        const QList<HtmlNode> cells = row.findByTag(QStringLiteral("td"));
        if (cells.size() < 4) {
            continue;
        }

        const QDateTime uploadTime = parseRuTorDate(cells.at(0).trimmedText());

        QString torrentDownloadUrl;
        QString magnetUri;
        QString detailUrl;
        QString title;

        const HtmlNode& titleCell = cells.at(1);
        for (const HtmlNode& a : titleCell.findByTag(QStringLiteral("a"))) {
            const QString href = a.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                if (magnetUri.isEmpty()) {
                    magnetUri = href;
                }
            } else if (a.hasClass(QStringLiteral("downgif")) || href.contains(QLatin1String("/download/"))) {
                if (torrentDownloadUrl.isEmpty()) {
                    torrentDownloadUrl = provider_utils::resolveUrl(base, href);
                }
            } else if (title.isEmpty() && href.contains(QLatin1String("/torrent/"))) {
                title = a.trimmedText().simplified();
                detailUrl = provider_utils::resolveUrl(base, href);
            }
        }
        if (title.isEmpty()) {
            continue;
        }

        const QString infoHash =
            !magnetUri.isEmpty() ? normalizeInfoHash(provider_utils::extractInfoHashFromMagnet(magnetUri)) : QString();
        if (magnetUri.isEmpty() && !infoHash.isEmpty()) {
            magnetUri = buildMagnetUri(infoHash, title);
        }

        const int sizeCellIdx = cells.size() >= 5 ? 3 : 2;
        const int peerCellIdx = cells.size() >= 5 ? 4 : 3;

        QString sizeText = cells.at(sizeCellIdx).trimmedText();
        sizeText.replace(QChar(0x00A0), QLatin1Char(' '));
        const qint64 sizeBytes = ReleaseMetadataParser::parseSizeToBytes(sizeText.simplified());

        int seeders = -1;
        int leechers = -1;
        const HtmlNode& peerCell = cells.at(peerCellIdx);
        if (const HtmlNode green = peerCell.findFirstByClass(QStringLiteral("green")); green.isValid()) {
            seeders = parseDigits(green.trimmedText());
        }
        if (const HtmlNode red = peerCell.findFirstByClass(QStringLiteral("red")); red.isValid()) {
            leechers = parseDigits(red.trimmedText());
        }

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!detailUrl.isEmpty()) {
            idKey = detailUrl;
        }

        TorrentResult item;
        item.id = QStringLiteral("rutor:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.detailUrl = detailUrl;
        item.magnetUri = magnetUri;
        item.torrentDownloadUrl = torrentDownloadUrl;
        item.infoHash = infoHash;
        item.category = inferRuTorCategory(title, hintCategory);
        item.sizeBytes = sizeBytes;
        item.seeders = seeders;
        item.leechers = leechers;
        item.uploadTime = uploadTime;

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

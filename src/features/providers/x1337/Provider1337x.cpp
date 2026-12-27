// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/x1337/Provider1337x.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDate>
#include <QDateTime>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QTime>
#include <QTimeZone>

namespace btsearcher {
namespace {

QString normalizeBaseUrl(const QString& baseUrl, const QString& fallback) {
    QString url = baseUrl.trimmed();
    if (url.isEmpty()) {
        url = fallback;
    }
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

RequestOptions buildRequestOptions(const SiteConfig& config) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    return options;
}

QString mapCategoryTo1337xSegment(Category category) {
    switch (category) {
    case Category::MoviesTV:
        return QStringLiteral("Movies");
    case Category::Games:
        return QStringLiteral("Games");
    case Category::Music:
        return QStringLiteral("Music");
    case Category::Software:
        return QStringLiteral("Apps");
    case Category::Anime:
        return QStringLiteral("Anime");
    case Category::Books:
        return QStringLiteral("Other");
    case Category::All:
    case Category::Other:
    default:
        return {};
    }
}

QString extractInfoHashFromMagnet(const QString& magnetUri) {
    static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9A-Fa-f]{40}|[A-Za-z2-7]{32}))"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto m = kBtihRe.match(magnetUri);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

int parseIntLoose(const QString& text) {
    QString cleaned;
    cleaned.reserve(text.size());
    for (const QChar ch : text) {
        if (ch.isDigit()) {
            cleaned.append(ch);
        }
    }
    if (cleaned.isEmpty()) {
        return -1;
    }
    bool ok = false;
    const int val = cleaned.toInt(&ok);
    return ok ? val : -1;
}

int monthFromShortName(const QString& token) {
    const QString lower = token.trimmed().toLower();
    if (lower.startsWith(QLatin1String("jan")))
        return 1;
    if (lower.startsWith(QLatin1String("feb")))
        return 2;
    if (lower.startsWith(QLatin1String("mar")))
        return 3;
    if (lower.startsWith(QLatin1String("apr")))
        return 4;
    if (lower.startsWith(QLatin1String("may")))
        return 5;
    if (lower.startsWith(QLatin1String("jun")))
        return 6;
    if (lower.startsWith(QLatin1String("jul")))
        return 7;
    if (lower.startsWith(QLatin1String("aug")))
        return 8;
    if (lower.startsWith(QLatin1String("sep")))
        return 9;
    if (lower.startsWith(QLatin1String("oct")))
        return 10;
    if (lower.startsWith(QLatin1String("nov")))
        return 11;
    if (lower.startsWith(QLatin1String("dec")))
        return 12;
    return 0;
}

QDateTime parse1337xDate(const QString& rawText) {
    const QString text = rawText.simplified();
    if (text.isEmpty()) {
        return {};
    }

    // Format 1: "Jan. 15th '24" or "May 2nd '25" or "Oct. 3rd 2023"
    static const QRegularExpression kMonthDayYearRe(
        QStringLiteral(R"(^([A-Za-z]{3,9})\.?\s+(\d{1,2})(?:st|nd|rd|th)?\s+'?(\d{2,4})$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kMonthDayYearRe.match(text); m.hasMatch()) {
        const int month = monthFromShortName(m.captured(1));
        const int day = m.captured(2).toInt();
        int year = m.captured(3).toInt();
        if (year < 100) {
            year += 2000;
        }
        const QDate date(year, month, day);
        if (date.isValid()) {
            return QDateTime(date, QTime(0, 0), QTimeZone::utc());
        }
    }

    // Format 2: "Sep. 5th 10:35am" (current UTC year)
    static const QRegularExpression kMonthDayTimeRe(
        QStringLiteral(R"(^([A-Za-z]{3,9})\.?\s+(\d{1,2})(?:st|nd|rd|th)?\s+(\d{1,2}):(\d{2})\s*(am|pm)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kMonthDayTimeRe.match(text); m.hasMatch()) {
        const int month = monthFromShortName(m.captured(1));
        const int day = m.captured(2).toInt();
        int hour = m.captured(3).toInt();
        const int minute = m.captured(4).toInt();
        const QString meridiem = m.captured(5).toLower();
        if (meridiem == QLatin1String("pm") && hour < 12) {
            hour += 12;
        } else if (meridiem == QLatin1String("am") && hour == 12) {
            hour = 0;
        }
        const QDate today = QDateTime::currentDateTimeUtc().date();
        const QDate date(today.year(), month, day);
        const QTime time(hour, minute);
        if (date.isValid() && time.isValid()) {
            return QDateTime(date, time, QTimeZone::utc());
        }
    }

    // Format 3: "10:35am" (today UTC)
    static const QRegularExpression kTimeOnlyRe(QStringLiteral(R"(^(\d{1,2}):(\d{2})\s*(am|pm)$)"),
                                                QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kTimeOnlyRe.match(text); m.hasMatch()) {
        int hour = m.captured(1).toInt();
        const int minute = m.captured(2).toInt();
        const QString meridiem = m.captured(3).toLower();
        if (meridiem == QLatin1String("pm") && hour < 12) {
            hour += 12;
        } else if (meridiem == QLatin1String("am") && hour == 12) {
            hour = 0;
        }
        const QDate today = QDateTime::currentDateTimeUtc().date();
        const QTime time(hour, minute);
        if (time.isValid()) {
            return QDateTime(today, time, QTimeZone::utc());
        }
    }

    // Fallback ISO date
    const QDateTime iso = QDateTime::fromString(text, Qt::ISODate);
    return iso.isValid() ? iso.toUTC() : QDateTime{};
}

qint64 parse1337xSize(const HtmlNode& sizeTd) {
    if (!sizeTd.isValid()) {
        return -1;
    }

    // 1337x embeds <span class="seeds">123</span> inside td.size (e.g. "1.4 GB123").
    // Extract the leading numeric value + storage unit before any appended digits.
    const QString rawText = sizeTd.innerText().simplified();
    static const QRegularExpression kLeadingSizeRe(QStringLiteral(R"(^([0-9][0-9.,\s]*\s*(?:[KMGTP]i?B|B)))"),
                                                   QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kLeadingSizeRe.match(rawText); m.hasMatch()) {
        return ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
    }

    return ReleaseMetadataParser::parseSizeToBytes(rawText);
}

Category detect1337xRowCategory(const HtmlNode& nameTd) {
    if (!nameTd.isValid()) {
        return Category::Other;
    }

    const auto icons = nameTd.findByTag(QStringLiteral("i"));
    for (const HtmlNode& icon : icons) {
        const QString cls = icon.attr(QStringLiteral("class")).toLower();
        if (cls.contains(QLatin1String("anime"))) {
            return Category::Anime;
        }
        if (cls.contains(QLatin1String("movie")) || cls.contains(QLatin1String("tv")) ||
            cls.contains(QLatin1String("hd")) || cls.contains(QLatin1String("divx")) ||
            cls.contains(QLatin1String("dvd")) || cls.contains(QLatin1String("h264")) ||
            cls.contains(QLatin1String("documentar"))) {
            return Category::MoviesTV;
        }
        if (cls.contains(QLatin1String("game")) || cls.contains(QLatin1String("pc")) ||
            cls.contains(QLatin1String("xbox")) || cls.contains(QLatin1String("ps"))) {
            return Category::Games;
        }
        if (cls.contains(QLatin1String("music")) || cls.contains(QLatin1String("mp3")) ||
            cls.contains(QLatin1String("flac")) || cls.contains(QLatin1String("audio"))) {
            return Category::Music;
        }
        if (cls.contains(QLatin1String("apps")) || cls.contains(QLatin1String("software")) ||
            cls.contains(QLatin1String("mac")) || cls.contains(QLatin1String("linux")) ||
            cls.contains(QLatin1String("android"))) {
            return Category::Software;
        }
        if (cls.contains(QLatin1String("book")) || cls.contains(QLatin1String("ebook")) ||
            cls.contains(QLatin1String("comic"))) {
            return Category::Books;
        }
    }

    return Category::Other;
}

QString resolveRelativeUrl(const QString& href, const QString& base) {
    QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return base + trimmed;
    }
    return base + QLatin1Char('/') + trimmed;
}

} // namespace

Provider1337x::Provider1337x() : m_magnetCache(std::make_shared<MagnetCache>()) {}

QString Provider1337x::id() const {
    return QStringLiteral("1337x");
}

QString Provider1337x::displayName() const {
    return QStringLiteral("1337x");
}

QString Provider1337x::defaultBaseUrl() const {
    return QStringLiteral("https://1337x.to");
}

QList<Category> Provider1337x::supportedCategories() const {
    return {
        Category::All,   Category::MoviesTV, Category::Books, Category::Games,
        Category::Music, Category::Software, Category::Anime,
    };
}

bool Provider1337x::requiresAuth() const {
    return false;
}

QUrl Provider1337x::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://1337x.to"));
    const QByteArray encodedTerm = QUrl::toPercentEncoding(query.queryText().trimmed());
    const QString catSegment = mapCategoryTo1337xSegment(query.category);

    QByteArray rawUrl = base.toUtf8();
    if (catSegment.isEmpty()) {
        rawUrl += "/search/" + encodedTerm + "/1/";
    } else {
        rawUrl += "/category-search/" + encodedTerm + "/" + catSegment.toUtf8() + "/1/";
    }
    return QUrl::fromEncoded(rawUrl);
}

std::expected<QList<TorrentResult>, QString> Provider1337x::parseSearchHtml(const QByteArray& html,
                                                                            const QString& baseUrl) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from 1337x"));
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://1337x.to"));
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse 1337x HTML document"));
    }

    const HtmlNode table = doc.findFirstByClass(QStringLiteral("table-list"));
    if (!table.isValid()) {
        return QList<TorrentResult>{};
    }

    const HtmlNode tbody = table.findFirstByTag(QStringLiteral("tbody"));
    const QList<HtmlNode> rows =
        tbody.isValid() ? tbody.findByTag(QStringLiteral("tr")) : table.findByTag(QStringLiteral("tr"));

    static const QRegularExpression kTorrentIdRe(QStringLiteral(R"(/torrent/(\d+)/)"));

    QList<TorrentResult> results;
    for (const HtmlNode& row : rows) {
        const HtmlNode nameTd = row.findFirstByClass(QStringLiteral("name"));
        if (!nameTd.isValid()) {
            continue;
        }

        HtmlNode torrentLink;
        const auto links = nameTd.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            if (link.attr(QStringLiteral("href")).contains(QLatin1String("/torrent/"))) {
                torrentLink = link;
                break;
            }
        }
        if (!torrentLink.isValid()) {
            continue;
        }

        const QString title = torrentLink.trimmedText().simplified();
        const QString detailUrl = resolveRelativeUrl(torrentLink.attr(QStringLiteral("href")), base);
        if (title.isEmpty() || detailUrl.isEmpty()) {
            continue;
        }

        QString torrentId;
        if (const auto m = kTorrentIdRe.match(detailUrl); m.hasMatch()) {
            torrentId = m.captured(1);
        }

        const HtmlNode seedsTd = row.findFirstByClass(QStringLiteral("seeds"));
        const HtmlNode leechesTd = row.findFirstByClass(QStringLiteral("leeches"));
        const HtmlNode dateTd = row.findFirstByClass(QStringLiteral("coll-date"));
        const HtmlNode sizeTd = row.findFirstByClass(QStringLiteral("size"));

        TorrentResult item;
        item.id = QStringLiteral("1337x:") + (!torrentId.isEmpty() ? torrentId : detailUrl);
        item.providerId = QStringLiteral("1337x");
        item.providerName = QStringLiteral("1337x");
        item.title = title;
        item.detailUrl = detailUrl;
        item.category = detect1337xRowCategory(nameTd);
        item.sizeBytes = parse1337xSize(sizeTd);
        item.seeders = seedsTd.isValid() ? parseIntLoose(seedsTd.trimmedText()) : -1;
        item.leechers = leechesTd.isValid() ? parseIntLoose(leechesTd.trimmedText()) : -1;
        item.uploadTime = dateTd.isValid() ? parse1337xDate(dateTd.trimmedText()) : QDateTime{};

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

QString Provider1337x::parseDetailMagnetHtml(const QByteArray& html) {
    if (html.isEmpty()) {
        return {};
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (doc.isValid()) {
        const auto links = doc.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                return href;
            }
        }
    }

    static const QRegularExpression kMagnetRe(QStringLiteral(R"(magnet:\?xt=urn:btih:[^"'\s<>]+)"),
                                              QRegularExpression::CaseInsensitiveOption);
    const QString text = QString::fromUtf8(html);
    if (const auto m = kMagnetRe.match(text); m.hasMatch()) {
        QString magnet = m.captured(0);
        magnet.replace(QLatin1String("&amp;"), QLatin1String("&"));
        return magnet;
    }

    return {};
}

void Provider1337x::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                           SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = buildRequestOptions(config);
    const Category requestedCategory = query.category;
    const int maxResults = query.maxResultsPerProvider;

    http.get(
        url, options, context,
        [base, requestedCategory, maxResults,
         cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QStringLiteral("1337x request was blocked by Cloudflare/anti-bot protection.")));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("1337x HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                return;
            }

            auto parsed = parseSearchHtml(resp.body, base);
            if (!parsed) {
                cb(std::unexpected(parsed.error()));
                return;
            }

            if (requestedCategory != Category::All) {
                for (TorrentResult& item : *parsed) {
                    if (item.category == Category::Other) {
                        item.category = requestedCategory;
                    }
                }
            }

            if (maxResults > 0 && parsed->size() > maxResults) {
                parsed->resize(maxResults);
            }
            cb(std::move(*parsed));
        });
}

void Provider1337x::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                   QObject* context, DetailCallback callback) {
    if (!callback) {
        return;
    }

    if (!item.magnetUri.trimmed().isEmpty()) {
        TorrentResult updated = item;
        if (updated.infoHash.isEmpty()) {
            updated.infoHash = extractInfoHashFromMagnet(updated.magnetUri);
        }
        callback(std::move(updated));
        return;
    }

    const QString detailUrl = item.detailUrl.trimmed();
    if (detailUrl.isEmpty()) {
        callback(std::unexpected(QStringLiteral("1337x detail URL is empty")));
        return;
    }

    {
        QMutexLocker lock(&m_magnetCache->mutex);
        const auto it = m_magnetCache->byDetailUrl.constFind(detailUrl);
        if (it != m_magnetCache->byDetailUrl.cend()) {
            TorrentResult updated = item;
            updated.magnetUri = it.value();
            if (updated.infoHash.isEmpty()) {
                updated.infoHash = extractInfoHashFromMagnet(updated.magnetUri);
            }
            callback(std::move(updated));
            return;
        }
    }

    const RequestOptions options = buildRequestOptions(config);
    auto cache = m_magnetCache;

    http.get(QUrl(detailUrl), options, context,
             [item, detailUrl, cache = std::move(cache),
              cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
                 if (!responseExpected) {
                     cb(std::unexpected(responseExpected.error()));
                     return;
                 }

                 const HttpResponse& resp = *responseExpected;
                 if (resp.isCloudflareOrBlocked) {
                     cb(std::unexpected(
                         QStringLiteral("1337x detail request was blocked by Cloudflare/anti-bot protection.")));
                     return;
                 }
                 if (!resp.isSuccess()) {
                     cb(std::unexpected(
                         QStringLiteral("1337x HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)));
                     return;
                 }

                 const QString magnet = parseDetailMagnetHtml(resp.body);
                 if (magnet.isEmpty()) {
                     cb(std::unexpected(QStringLiteral("Magnet link not found on 1337x detail page")));
                     return;
                 }

                 {
                     QMutexLocker lock(&cache->mutex);
                     cache->byDetailUrl.insert(detailUrl, magnet);
                 }

                 TorrentResult updated = item;
                 updated.magnetUri = magnet;
                 if (updated.infoHash.isEmpty()) {
                     updated.infoHash = extractInfoHashFromMagnet(magnet);
                 }
                 cb(std::move(updated));
             });
}

} // namespace btsearcher

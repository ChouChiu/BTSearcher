// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/rutracker/RuTrackerProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/encoding/Cp1251Codec.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QTimeZone>

namespace btsearcher {
namespace {

QString authRequiredMessage() {
    return QCoreApplication::translate(
        "btsearcher::RuTrackerProvider",
        "RuTracker requires authentication. Please log in via Settings -> RuTracker."
    );
}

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

bool hasHeaderIgnoreCase(const QMap<QByteArray, QByteArray>& headers, const QByteArray& name) {
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        if (it.key().compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

RequestOptions buildRequestOptions(const SiteConfig& config, const QString& baseUrl) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }

    if (!hasHeaderIgnoreCase(options.headers, "Accept")) {
        options.headers.insert(
            "Accept",
            "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"
        );
    }
    if (!hasHeaderIgnoreCase(options.headers, "Accept-Language")) {
        options.headers.insert("Accept-Language", "ru-RU,ru;q=0.9,en-US;q=0.8,en;q=0.7");
    }
    if (!hasHeaderIgnoreCase(options.headers, "Referer")) {
        const QString normalized = normalizeBaseUrl(baseUrl, QStringLiteral("https://rutracker.org"));
        options.headers.insert("Referer", (normalized + QStringLiteral("/forum/index.php")).toUtf8());
    }

    return options;
}

QString extractInfoHashFromMagnet(const QString& magnetUri) {
    static const QRegularExpression kBtihRe(
        QStringLiteral(R"(xt=urn:btih:([0-9A-Fa-f]{40}|[A-Za-z2-7]{32}))"),
        QRegularExpression::CaseInsensitiveOption
    );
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
    const int value = cleaned.toInt(&ok);
    return ok ? value : -1;
}

Category mapRuTrackerForumToCategory(const QString& forumName) {
    const QString lower = forumName.trimmed().toLower();
    if (lower.isEmpty()) {
        return Category::Other;
    }

    // Check Anime first because anime forums often contain video/HD keywords.
    if (lower.contains(QStringLiteral("аниме"))
        || lower.contains(QStringLiteral("манга"))
        || lower.contains(QStringLiteral("anime"))
        || lower.contains(QStringLiteral("manga"))) {
        return Category::Anime;
    }

    // Check Books/Audiobooks before Audio/Music.
    if (lower.contains(QStringLiteral("книг"))
        || lower.contains(QStringLiteral("аудиокниг"))
        || lower.contains(QStringLiteral("литератур"))
        || lower.contains(QStringLiteral("журнал"))
        || lower.contains(QStringLiteral("комикс"))
        || lower.contains(QStringLiteral("учебн"))
        || lower.contains(QStringLiteral("book"))
        || lower.contains(QStringLiteral("comic"))
        || lower.contains(QStringLiteral("magazine"))) {
        return Category::Books;
    }

    if (lower.contains(QStringLiteral("игр"))
        || lower.contains(QStringLiteral("game"))
        || lower.contains(QStringLiteral("playstation"))
        || lower.contains(QStringLiteral("xbox"))
        || lower.contains(QStringLiteral("nintendo"))
        || lower.contains(QStringLiteral("psp"))) {
        return Category::Games;
    }

    if (lower.contains(QStringLiteral("музык"))
        || lower.contains(QStringLiteral("lossless"))
        || lower.contains(QStringLiteral("flac"))
        || lower.contains(QStringLiteral("mp3"))
        || lower.contains(QStringLiteral("дискограф"))
        || lower.contains(QStringLiteral("саундтрек"))
        || lower.contains(QStringLiteral("рок"))
        || lower.contains(QStringLiteral("джаз"))
        || lower.contains(QStringLiteral("классическ"))
        || lower.contains(QStringLiteral("электронн"))
        || lower.contains(QStringLiteral("music"))
        || lower.contains(QStringLiteral("soundtrack"))
        || lower.contains(QStringLiteral("audio"))) {
        return Category::Music;
    }

    if (lower.contains(QStringLiteral("программ"))
        || lower.contains(QStringLiteral("софт"))
        || lower.contains(QStringLiteral("операционн"))
        || lower.contains(QStringLiteral("windows"))
        || lower.contains(QStringLiteral("linux"))
        || lower.contains(QStringLiteral("macos"))
        || lower.contains(QStringLiteral("android"))
        || lower.contains(QStringLiteral("драйвер"))
        || lower.contains(QStringLiteral("утилит"))
        || lower.contains(QStringLiteral("офис"))
        || lower.contains(QStringLiteral("software"))
        || lower.contains(QStringLiteral("system"))) {
        return Category::Software;
    }

    if (lower.contains(QStringLiteral("кино"))
        || lower.contains(QStringLiteral("фильм"))
        || lower.contains(QStringLiteral("сериал"))
        || lower.contains(QStringLiteral("видео"))
        || lower.contains(QStringLiteral("мульт"))
        || lower.contains(QStringLiteral("документальн"))
        || lower.contains(QStringLiteral("тв"))
        || lower.contains(QStringLiteral("телепередач"))
        || lower.contains(QStringLiteral("hd video"))
        || lower.contains(QStringLiteral("blu-ray"))
        || lower.contains(QStringLiteral("dvd"))
        || lower.contains(QStringLiteral("movie"))
        || lower.contains(QStringLiteral("film"))
        || lower.contains(QStringLiteral("series"))
        || lower.contains(QStringLiteral("tv"))) {
        return Category::MoviesTV;
    }

    return Category::Other;
}

bool isRuTrackerLoginPage(const HtmlDocument& doc, const QString& decodedHtml) {
    if (doc.findById(QStringLiteral("login-form-full")).isValid()) {
        return true;
    }

    const auto forms = doc.findByTag(QStringLiteral("form"));
    for (const HtmlNode& form : forms) {
        const QString action = form.attr(QStringLiteral("action")).toLower();
        if (action.contains(QLatin1String("login.php"))) {
            const auto inputs = form.findByTag(QStringLiteral("input"));
            for (const HtmlNode& input : inputs) {
                const QString name = input.attr(QStringLiteral("name")).toLower();
                if (name == QLatin1String("login_username")
                    || name == QLatin1String("login_password")) {
                    return true;
                }
            }
        }
    }

    return decodedHtml.contains(QStringLiteral("Введите ваше имя и пароль"), Qt::CaseInsensitive)
        || decodedHtml.contains(QStringLiteral("Для просмотра этого форума вы должны быть авторизованы"), Qt::CaseInsensitive)
        || decodedHtml.contains(QStringLiteral("name=\"login_username\""), Qt::CaseInsensitive);
}

QString extractTopicId(const HtmlNode& row, const HtmlNode& titleLink) {
    QString topicId = row.attr(QStringLiteral("data-topic_id")).trimmed();
    if (!topicId.isEmpty()) {
        return topicId;
    }

    static const QRegularExpression kRowIdRe(QStringLiteral(R"(trs-tr-(\d+))"));
    if (const auto m = kRowIdRe.match(row.attr(QStringLiteral("id"))); m.hasMatch()) {
        return m.captured(1);
    }

    static const QRegularExpression kHrefIdRe(QStringLiteral(R"(viewtopic\.php\?[^"']*?\bt=(\d+))"));
    if (const auto m = kHrefIdRe.match(titleLink.attr(QStringLiteral("href"))); m.hasMatch()) {
        return m.captured(1);
    }

    return {};
}

qint64 parseRuTrackerSize(const HtmlNode& sizeTd) {
    if (!sizeTd.isValid()) {
        return -1;
    }

    const QString tsText = sizeTd.attr(QStringLiteral("data-ts_text")).trimmed();
    if (!tsText.isEmpty()) {
        bool ok = false;
        const qint64 bytes = tsText.toLongLong(&ok);
        if (ok && bytes >= 0) {
            return bytes;
        }
    }

    const HtmlNode dlLink = sizeTd.findFirstByClass(QStringLiteral("tr-dl"));
    QString text = dlLink.isValid() ? dlLink.trimmedText() : sizeTd.trimmedText();
    text.replace(QChar(0x2193), QLatin1Char(' ')); // ↓ download arrow
    text.replace(QChar(0x00A0), QLatin1Char(' '));
    text = text.simplified();
    return ReleaseMetadataParser::parseSizeToBytes(text);
}

QDateTime parseRuTrackerUploadTime(const HtmlNode& row) {
    QList<HtmlNode> tds;
    for (const HtmlNode& child : row.children()) {
        if (child.tag() == QLatin1String("td")) {
            tds.append(child);
        }
    }
    if (tds.isEmpty()) {
        return {};
    }

    // Prefer the last column's data-ts_text Unix epoch timestamp.
    for (qsizetype i = tds.size() - 1; i >= 0; --i) {
        const HtmlNode& td = tds.at(i);
        if (td.hasClass(QStringLiteral("tor-size"))
            || td.hasClass(QStringLiteral("seedmed"))
            || td.hasClass(QStringLiteral("leechmed"))) {
            continue;
        }
        const QString tsText = td.attr(QStringLiteral("data-ts_text")).trimmed();
        if (tsText.isEmpty()) {
            continue;
        }
        bool ok = false;
        const qint64 epoch = tsText.toLongLong(&ok);
        // On last column accept any positive Unix timestamp; on earlier columns require >= 2000-01-01.
        if (ok && epoch > 0 && (i == tds.size() - 1 || epoch >= 946684800LL)) {
            return QDateTime::fromSecsSinceEpoch(epoch, QTimeZone::utc());
        }
    }

    return {};
}

} // namespace

RuTrackerProvider::RuTrackerProvider()
    : m_magnetCache(std::make_shared<MagnetCache>()) {}

QString RuTrackerProvider::id() const {
    return QStringLiteral("rutracker");
}

QString RuTrackerProvider::displayName() const {
    return QStringLiteral("RuTracker");
}

QString RuTrackerProvider::defaultBaseUrl() const {
    return QStringLiteral("https://rutracker.org");
}

QList<Category> RuTrackerProvider::supportedCategories() const {
    return {
        Category::All,
        Category::MoviesTV,
        Category::Books,
        Category::Games,
        Category::Music,
        Category::Software,
        Category::Anime,
    };
}

bool RuTrackerProvider::requiresAuth() const {
    return true;
}

QUrl RuTrackerProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://rutracker.org"));
    const QString term = query.queryText().trimmed();
    const QByteArray encodedTerm = Cp1251Codec::percentEncodeCp1251(term, false);
    const QByteArray rawUrl = base.toUtf8() + "/forum/tracker.php?nm=" + encodedTerm;
    return QUrl::fromEncoded(rawUrl);
}

std::expected<QList<TorrentResult>, QString> RuTrackerProvider::parseSearchHtml(
    const QByteArray& rawCp1251Html,
    const QString& baseUrl
) {
    if (rawCp1251Html.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty response from RuTracker"));
    }

    const QString base = normalizeBaseUrl(baseUrl, QStringLiteral("https://rutracker.org"));
    const QString decodedHtml = Cp1251Codec::decode(rawCp1251Html);
    const HtmlDocument doc = HtmlDocument::parse(decodedHtml);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse RuTracker HTML document"));
    }

    const HtmlNode table = doc.findById(QStringLiteral("tor-tbl"));
    QList<HtmlNode> rows;
    if (table.isValid()) {
        const HtmlNode tbody = table.findFirstByTag(QStringLiteral("tbody"));
        rows = tbody.isValid() ? tbody.findByTag(QStringLiteral("tr")) : table.findByTag(QStringLiteral("tr"));
    } else {
        const auto candidates = doc.findByClass(QStringLiteral("hl-tr"));
        for (const HtmlNode& node : candidates) {
            if (node.tag() == QLatin1String("tr")) {
                rows.append(node);
            }
        }
    }

    if (!table.isValid() && rows.isEmpty() && isRuTrackerLoginPage(doc, decodedHtml)) {
        return std::unexpected(authRequiredMessage());
    }

    QList<TorrentResult> results;
    for (const HtmlNode& row : rows) {
        HtmlNode titleLink = row.findFirstByClass(QStringLiteral("tLink"));
        if (!titleLink.isValid()) {
            const auto links = row.findByTag(QStringLiteral("a"));
            for (const HtmlNode& link : links) {
                if (link.attr(QStringLiteral("href")).contains(QLatin1String("viewtopic.php"))) {
                    titleLink = link;
                    break;
                }
            }
        }
        if (!titleLink.isValid()) {
            continue;
        }

        const QString topicId = extractTopicId(row, titleLink);
        const QString title = titleLink.trimmedText().simplified();
        if (topicId.isEmpty() || title.isEmpty()) {
            continue;
        }

        QString forumName;
        const HtmlNode forumCol = row.findFirstByClass(QStringLiteral("f-name-col"));
        if (forumCol.isValid()) {
            const HtmlNode forumLink = forumCol.findFirstByTag(QStringLiteral("a"));
            forumName = forumLink.isValid() ? forumLink.trimmedText().simplified() : forumCol.trimmedText().simplified();
        } else {
            const HtmlNode forumLink = row.findFirstByClass(QStringLiteral("f"));
            if (forumLink.isValid()) {
                forumName = forumLink.trimmedText().simplified();
            }
        }

        const HtmlNode sizeTd = row.findFirstByClass(QStringLiteral("tor-size"));
        const HtmlNode seedNode = row.findFirstByClass(QStringLiteral("seedmed"));
        const HtmlNode leechNode = row.findFirstByClass(QStringLiteral("leechmed"));

        TorrentResult item;
        item.id = QStringLiteral("rutracker:") + topicId;
        item.providerId = QStringLiteral("rutracker");
        item.providerName = QStringLiteral("RuTracker");
        item.title = title;
        item.detailUrl = base + QStringLiteral("/forum/viewtopic.php?t=") + topicId;
        item.torrentDownloadUrl = base + QStringLiteral("/forum/dl.php?t=") + topicId;
        item.requiresAuthForDownload = true;
        item.category = mapRuTrackerForumToCategory(forumName);
        item.sizeBytes = parseRuTrackerSize(sizeTd);
        item.seeders = seedNode.isValid() ? parseIntLoose(seedNode.trimmedText()) : -1;
        item.leechers = leechNode.isValid() ? parseIntLoose(leechNode.trimmedText()) : -1;
        item.uploadTime = parseRuTrackerUploadTime(row);

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

QString RuTrackerProvider::parseTopicMagnetHtml(const QByteArray& rawCp1251Html) {
    if (rawCp1251Html.isEmpty()) {
        return {};
    }

    const QString decodedHtml = Cp1251Codec::decode(rawCp1251Html);
    const HtmlDocument doc = HtmlDocument::parse(decodedHtml);
    if (doc.isValid()) {
        const HtmlNode magnetLink = doc.findFirstByClass(QStringLiteral("magnet-link"));
        if (magnetLink.isValid()) {
            const QString href = magnetLink.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                return href;
            }
        }

        const auto links = doc.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.startsWith(QLatin1String("magnet:?xt="), Qt::CaseInsensitive)) {
                return href;
            }
        }
    }

    static const QRegularExpression kMagnetRe(
        QStringLiteral(R"(magnet:\?xt=urn:btih:[^"'\s<>]+)"),
        QRegularExpression::CaseInsensitiveOption
    );
    if (const auto m = kMagnetRe.match(decodedHtml); m.hasMatch()) {
        QString magnet = m.captured(0);
        magnet.replace(QLatin1String("&amp;"), QLatin1String("&"));
        return magnet;
    }

    return {};
}

void RuTrackerProvider::search(
    const SearchQuery& query,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    SearchCallback callback
) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    const RequestOptions options = buildRequestOptions(config, base);
    const int maxResults = query.maxResultsPerProvider;

    http.get(
        url,
        options,
        context,
        [base, maxResults, cb = std::move(callback)](std::expected<HttpResponse, QString> responseExpected) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.finalUrl.path().contains(QLatin1String("login.php"), Qt::CaseInsensitive)) {
                cb(std::unexpected(authRequiredMessage()));
                return;
            }
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QCoreApplication::translate(
                    "btsearcher::RuTrackerProvider",
                    "RuTracker request was blocked by anti-bot protection."
                )));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("RuTracker HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)
                ));
                return;
            }

            auto parsed = parseSearchHtml(resp.body, base);
            if (!parsed) {
                cb(std::unexpected(parsed.error()));
                return;
            }

            if (maxResults > 0 && parsed->size() > maxResults) {
                parsed->resize(maxResults);
            }
            cb(std::move(*parsed));
        }
    );
}

void RuTrackerProvider::resolveDetails(
    const TorrentResult& item,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    DetailCallback callback
) {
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
        callback(std::unexpected(QStringLiteral("RuTracker detail URL is empty")));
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

    const QString base = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = buildRequestOptions(config, base);
    auto cache = m_magnetCache;

    http.get(
        QUrl(detailUrl),
        options,
        context,
        [item, detailUrl, cache = std::move(cache), cb = std::move(callback)](
            std::expected<HttpResponse, QString> responseExpected
        ) mutable {
            if (!responseExpected) {
                cb(std::unexpected(responseExpected.error()));
                return;
            }

            const HttpResponse& resp = *responseExpected;
            if (resp.finalUrl.path().contains(QLatin1String("login.php"), Qt::CaseInsensitive)) {
                cb(std::unexpected(authRequiredMessage()));
                return;
            }
            if (resp.isCloudflareOrBlocked) {
                cb(std::unexpected(QCoreApplication::translate(
                    "btsearcher::RuTrackerProvider",
                    "RuTracker detail request was blocked by anti-bot protection."
                )));
                return;
            }
            if (!resp.isSuccess()) {
                cb(std::unexpected(
                    QStringLiteral("RuTracker HTTP error %1: %2").arg(resp.statusCode).arg(resp.errorString)
                ));
                return;
            }

            const QString magnet = parseTopicMagnetHtml(resp.body);
            if (magnet.isEmpty()) {
                const QString decoded = Cp1251Codec::decode(resp.body);
                const HtmlDocument doc = HtmlDocument::parse(decoded);
                if (doc.isValid() && isRuTrackerLoginPage(doc, decoded)) {
                    cb(std::unexpected(authRequiredMessage()));
                    return;
                }
                cb(std::move(item));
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
        }
    );
}

} // namespace btsearcher

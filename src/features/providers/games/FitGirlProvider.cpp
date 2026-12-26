// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/FitGirlProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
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
    const QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
        || trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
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

QString htmlUnescape(const QString& htmlFragment) {
    if (htmlFragment.isEmpty()) {
        return {};
    }
    const HtmlDocument doc = HtmlDocument::parse(
        QStringLiteral("<span>") + htmlFragment + QStringLiteral("</span>")
    );
    if (!doc.isValid()) {
        return htmlFragment.trimmed();
    }
    return doc.root().trimmedText().simplified();
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const QRegularExpression kBtihRe(
        QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
        QRegularExpression::CaseInsensitiveOption
    );
    const auto m = kBtihRe.match(magnet);
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QDateTime parseWpDateGmt(const QString& dateGmt) {
    const QString trimmed = dateGmt.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    QDateTime dt = QDateTime::fromString(trimmed, Qt::ISODate);
    if (!dt.isValid()) {
        return {};
    }
    if (dt.timeSpec() == Qt::LocalTime) {
        dt = QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
    } else {
        dt = dt.toUTC();
    }
    return dt;
}

qint64 extractRepackSizeBytes(const QString& plainText) {
    static const QRegularExpression kRepackSizeRe(
        QStringLiteral(R"(Repack\s+Size\s*:\s*(?:from\s+)?([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
        QRegularExpression::CaseInsensitiveOption
    );
    if (const auto m = kRepackSizeRe.match(plainText); m.hasMatch()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }

    static const QRegularExpression kFromSizeRe(
        QStringLiteral(R"(\bfrom\s+([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB))\b)"),
        QRegularExpression::CaseInsensitiveOption
    );
    if (const auto m = kFromSizeRe.match(plainText); m.hasMatch()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }

    static const QRegularExpression kOriginalSizeRe(
        QStringLiteral(R"(Original\s+Size\s*:\s*([0-9]+(?:[.,][0-9]+)?\s*(?:[KMGTP]i?B|KB|MB|GB|TB)))"),
        QRegularExpression::CaseInsensitiveOption
    );
    if (const auto m = kOriginalSizeRe.match(plainText); m.hasMatch()) {
        const qint64 bytes = ReleaseMetadataParser::parseSizeToBytes(m.captured(1));
        if (bytes > 0) {
            return bytes;
        }
    }

    return -1;
}

QString extractGameVersionAndDlc(const QString& title, const QString& plainContent) {
    // Match version + optional "+ DLC/Bonus/Expansion/Hotfix..." clauses in title.
    static const QRegularExpression kVerWithDlcRe(
        QStringLiteral(
            R"(((?:v|ver\.?|version\s*)\d+(?:\.\d+)+[a-z0-9._-]*|Build\s+\d+)(?:\s*(?:/|\+)\s*[^|\[\]()\r\n]+)?)"
        ),
        QRegularExpression::CaseInsensitiveOption
    );

    if (const auto m = kVerWithDlcRe.match(title); m.hasMatch()) {
        QString captured = m.captured(0).simplified();
        // Trim trailing separators
        while (captured.endsWith(QLatin1Char('-')) || captured.endsWith(QLatin1Char(','))
               || captured.endsWith(QLatin1Char(';'))) {
            captured.chop(1);
            captured = captured.trimmed();
        }
        return captured;
    }

    static const QRegularExpression kDlcOnlyRe(
        QStringLiteral(R"(\+\s*(?:All\s+DLCs?|\d+\s+DLCs?|Bonus\s+[^|\[\]()\r\n]+))"),
        QRegularExpression::CaseInsensitiveOption
    );
    if (const auto m = kDlcOnlyRe.match(title); m.hasMatch()) {
        return m.captured(0).simplified();
    }

    if (const auto m = kVerWithDlcRe.match(plainContent); m.hasMatch()) {
        return m.captured(1).simplified();
    }

    return {};
}

void extractLinksFromHtml(
    const QString& html,
    const QString& baseUrl,
    QString& magnetUri,
    QString& torrentDownloadUrl
) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (doc.isValid()) {
        const QList<HtmlNode> links = doc.findByTag(QStringLiteral("a"));
        for (const HtmlNode& link : links) {
            const QString href = link.attr(QStringLiteral("href")).trimmed();
            if (href.isEmpty()) {
                continue;
            }
            if (magnetUri.isEmpty() && href.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
                magnetUri = href;
            } else if (torrentDownloadUrl.isEmpty()
                       && (href.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)
                           || href.contains(QLatin1String(".torrent?"), Qt::CaseInsensitive))) {
                torrentDownloadUrl = resolveUrl(baseUrl, href);
            }
        }
    }

    if (magnetUri.isEmpty()) {
        static const QRegularExpression kMagnetRe(
            QStringLiteral(R"(magnet:\?xt=urn:btih:[A-Za-z0-9]{32,40}[^"'\s<>]*)"),
            QRegularExpression::CaseInsensitiveOption
        );
        if (const auto m = kMagnetRe.match(html); m.hasMatch()) {
            QString raw = m.captured(0);
            raw.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            magnetUri = raw;
        }
    }
}

} // namespace

QString FitGirlProvider::id() const {
    return QString::fromLatin1(kId);
}

QString FitGirlProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString FitGirlProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> FitGirlProvider::supportedCategories() const {
    return {Category::All, Category::Games};
}

bool FitGirlProvider::requiresAuth() const {
    return false;
}

void FitGirlProvider::search(
    const SearchQuery& query,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    SearchCallback callback
) {
    if (!callback) {
        return;
    }

    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    QUrl url(baseUrl + QStringLiteral("/wp-json/wp/v2/posts"));
    QUrlQuery urlQuery;
    urlQuery.addQueryItem(QStringLiteral("search"), term);
    urlQuery.addQueryItem(QStringLiteral("per_page"), QStringLiteral("20"));
    urlQuery.addQueryItem(QStringLiteral("_fields"), QStringLiteral("id,date_gmt,link,title,content"));
    url.setQuery(urlQuery);

    const int maxResults = query.maxResultsPerProvider;
    const QString providerDisplayName = displayName();

    http.get(
        url,
        buildRequestOptions(config),
        context,
        [baseUrl, maxResults, providerDisplayName, cb = std::move(callback)](
            std::expected<HttpResponse, QString> resp
        ) mutable {
            if (!resp) {
                cb(std::unexpected(resp.error()));
                return;
            }
            if (!resp->isSuccess()) {
                cb(std::unexpected(formatHttpError(providerDisplayName, *resp)));
                return;
            }

            auto parsed = parseWpPostsJson(resp->body, baseUrl);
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

void FitGirlProvider::resolveDetails(
    const TorrentResult& item,
    const SiteConfig& config,
    HttpClient& http,
    QObject* context,
    DetailCallback callback
) {
    if (!callback) {
        return;
    }

    if (!item.magnetUri.isEmpty() || item.detailUrl.trimmed().isEmpty()) {
        callback(item);
        return;
    }

    const QString baseUrl = normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    http.get(
        QUrl(item.detailUrl),
        buildRequestOptions(config),
        context,
        [item, baseUrl, cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
            if (!resp || !resp->isSuccess()) {
                cb(item);
                return;
            }
            TorrentResult resolved = item;
            extractLinksFromHtml(
                QString::fromUtf8(resp->body),
                baseUrl,
                resolved.magnetUri,
                resolved.torrentDownloadUrl
            );
            if (resolved.infoHash.isEmpty() && !resolved.magnetUri.isEmpty()) {
                resolved.infoHash = extractInfoHashFromMagnet(resolved.magnetUri);
            }
            ReleaseMetadataParser::enrich(resolved);
            cb(std::move(resolved));
        }
    );
}

std::expected<QList<TorrentResult>, QString> FitGirlProvider::parseWpPostsJson(
    const QByteArray& json,
    const QString& baseUrl
) {
    if (json.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from FitGirl Repacks"));
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return std::unexpected(
            QStringLiteral("Failed to parse FitGirl WP JSON: %1").arg(parseError.errorString())
        );
    }
    if (!doc.isArray()) {
        return std::unexpected(QStringLiteral("Unexpected FitGirl WP JSON payload: expected array"));
    }

    const QString effectiveBase = normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    const QJsonArray posts = doc.array();

    QList<TorrentResult> results;
    results.reserve(posts.size());

    for (const QJsonValue& value : posts) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject post = value.toObject();

        const QString rawTitle = post.value(QStringLiteral("title"))
                                     .toObject()
                                     .value(QStringLiteral("rendered"))
                                     .toString();
        const QString title = htmlUnescape(rawTitle);
        if (title.isEmpty()) {
            continue;
        }

        const QString contentHtml = post.value(QStringLiteral("content"))
                                        .toObject()
                                        .value(QStringLiteral("rendered"))
                                        .toString();
        const QString link = resolveUrl(effectiveBase, post.value(QStringLiteral("link")).toString());
        const QDateTime uploadTime = parseWpDateGmt(post.value(QStringLiteral("date_gmt")).toString());

        QString magnetUri;
        QString torrentDownloadUrl;
        extractLinksFromHtml(contentHtml, effectiveBase, magnetUri, torrentDownloadUrl);

        QString plainContent;
        if (!contentHtml.isEmpty()) {
            const HtmlDocument contentDoc = HtmlDocument::parse(contentHtml);
            if (contentDoc.isValid()) {
                plainContent = contentDoc.root().innerText();
            }
        }

        const qint64 repackSize = extractRepackSizeBytes(plainContent);
        const QString versionInfo = extractGameVersionAndDlc(title, plainContent);

        const qint64 postId = static_cast<qint64>(post.value(QStringLiteral("id")).toDouble(-1.0));
        const QString infoHash = extractInfoHashFromMagnet(magnetUri);

        TorrentResult result;
        if (postId >= 0) {
            result.id = QStringLiteral("fitgirl:") + QString::number(postId);
        } else if (!infoHash.isEmpty()) {
            result.id = QStringLiteral("fitgirl:") + infoHash;
        } else {
            result.id = QStringLiteral("fitgirl:") + (!link.isEmpty() ? link : title);
        }

        result.providerId = QString::fromLatin1(kId);
        result.providerName = QString::fromLatin1(kDisplayName);
        result.title = title;
        result.detailUrl = link;
        result.magnetUri = magnetUri;
        result.torrentDownloadUrl = torrentDownloadUrl;
        result.infoHash = infoHash;
        result.category = Category::Games;
        result.sizeBytes = repackSize;
        result.uploadTime = uploadTime;
        if (!versionInfo.isEmpty()) {
            result.version = versionInfo;
        }
        appendUniqueTag(result.extraTags, QStringLiteral("FitGirl Repack"));

        ReleaseMetadataParser::enrich(result);
        results.append(std::move(result));
    }

    return results;
}

} // namespace btsearcher

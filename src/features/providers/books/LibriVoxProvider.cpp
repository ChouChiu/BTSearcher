// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/LibriVoxProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

using nlohmann::json;

QString deriveArchiveTorrentUrl(const QString& archiveUrl) {
    static const RE2 kArchiveDetailsRe(R"(archive\.org/details/([A-Za-z0-9._-]+))");
    std::string idCap;
    if (RE2::PartialMatch(archiveUrl.toStdString(), kArchiveDetailsRe, &idCap)) {
        const QString identifier = QString::fromStdString(idCap);
        return QStringLiteral("https://archive.org/download/%1/%1_archive.torrent").arg(identifier);
    }
    return {};
}

} // namespace

QString LibriVoxProvider::id() const {
    return QString::fromLatin1(kId);
}

QString LibriVoxProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString LibriVoxProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> LibriVoxProvider::supportedCategories() const {
    return {Category::All, Category::Books, Category::Music};
}

bool LibriVoxProvider::requiresAuth() const {
    return false;
}

QUrl LibriVoxProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/api/feed/audiobooks/?title=^frankenstein&format=json&limit=1"));
}

QUrl LibriVoxProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/api/feed/audiobooks/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("title"), QStringLiteral("^") + term);
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    const int limit = std::clamp(query.maxResultsPerProvider > 0 ? query.maxResultsPerProvider : 25, 1, 50);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(q);
    return url;
}

void LibriVoxProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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

    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/json");

    http.get(url, options, context,
             [base, cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
                 if (!response) {
                     cb(std::unexpected(response.error()));
                     return;
                 }
                 // LibriVox API returns HTTP 404 JSON when no audiobooks match a title prefix.
                 if (response->statusCode == 404) {
                     cb(QList<TorrentResult>{});
                     return;
                 }
                 if (!response->isSuccess()) {
                     cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 cb(parseBooksJson(response->body, base));
             });
}

void LibriVoxProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                      QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> LibriVoxProvider::parseBooksJson(const QByteArray& raw,
                                                                              const QString& baseUrl) {
    if (raw.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty JSON response from LibriVox"));
    }

    const json doc = json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return std::unexpected(QStringLiteral("Failed to parse LibriVox JSON"));
    }
    if (!doc.contains("books") || !doc["books"].is_array()) {
        return QList<TorrentResult>{};
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;
    results.reserve(static_cast<qsizetype>(doc["books"].size()));

    for (const auto& book : doc["books"]) {
        if (!book.is_object()) {
            continue;
        }
        const QString title = provider_utils::jsonString(book, "title");
        if (title.isEmpty()) {
            continue;
        }

        const QString bookId = provider_utils::jsonString(book, "id");
        const QString librivoxUrl = provider_utils::resolveUrl(base, provider_utils::jsonString(book, "url_librivox"));
        const QString archiveUrl = provider_utils::jsonString(book, "url_iarchive");
        const QString zipUrl = provider_utils::jsonString(book, "url_zip_file");
        const QString language = provider_utils::jsonString(book, "language");
        const QString totalTime = provider_utils::jsonString(book, "totaltime");
        const QString descHtml = provider_utils::jsonString(book, "description");

        QStringList authors;
        if (book.contains("authors") && book["authors"].is_array()) {
            for (const auto& a : book["authors"]) {
                if (!a.is_object()) {
                    continue;
                }
                const QString full = (provider_utils::jsonString(a, "first_name") + QLatin1Char(' ') +
                                      provider_utils::jsonString(a, "last_name"))
                                         .trimmed();
                if (!full.isEmpty()) {
                    authors.append(full);
                }
            }
        }

        const QString archiveTorrent = deriveArchiveTorrentUrl(archiveUrl);

        TorrentResult item;
        item.id = QStringLiteral("librivox:") + (!bookId.isEmpty() ? bookId : librivoxUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = authors.isEmpty()
                         ? (title + QStringLiteral(" [Audiobook]"))
                         : QStringLiteral("%1 — %2 [Audiobook]").arg(title, authors.join(QStringLiteral(", ")));
        item.detailUrl = !librivoxUrl.isEmpty() ? librivoxUrl : archiveUrl;
        if (!archiveTorrent.isEmpty()) {
            item.torrentDownloadUrl = archiveTorrent;
            item.isDirectDownload = false;
        } else {
            item.torrentDownloadUrl = zipUrl;
            item.isDirectDownload = true;
            provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Direct"));
        }
        item.category = Category::Books;
        item.overview = provider_utils::htmlFragmentToPlainText(descHtml).left(400);

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Audiobook"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Public Domain"));
        if (!language.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, language);
        }
        if (!totalTime.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, totalTime);
        }

        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

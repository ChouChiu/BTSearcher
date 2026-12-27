// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/books/GutenbergProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <pugixml.hpp>

#include <re2/re2.h>
#include <string>
#include <utility>

namespace btsearcher {

QString GutenbergProvider::id() const {
    return QString::fromLatin1(kId);
}

QString GutenbergProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString GutenbergProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> GutenbergProvider::supportedCategories() const {
    return {Category::All, Category::Books};
}

bool GutenbergProvider::requiresAuth() const {
    return false;
}

QUrl GutenbergProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/ebooks/search.opds/?query=frankenstein"));
}

QUrl GutenbergProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = query.queryText().trimmed();
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/ebooks/search.opds/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), term);
    url.setQuery(q);
    return url;
}

void GutenbergProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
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
    RequestOptions options = provider_utils::buildRequestOptions(config);
    options.headers.insert("Accept", "application/atom+xml, application/xml, text/xml");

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
                 auto parsed = parseOpdsAtomXml(response->body, base);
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

void GutenbergProvider::resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http,
                                       QObject* context, DetailCallback callback) {
    Q_UNUSED(config);
    Q_UNUSED(http);
    Q_UNUSED(context);
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> GutenbergProvider::parseOpdsAtomXml(const QByteArray& xml,
                                                                                 const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Empty OPDS response from Project Gutenberg"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(QStringLiteral("Failed to parse Project Gutenberg OPDS XML: %1")
                                   .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node feed = doc.child("feed");
    if (!feed) {
        return std::unexpected(QStringLiteral("Invalid Project Gutenberg OPDS XML: missing <feed>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    static const RE2 kBookIdRe(R"(/ebooks/(\d+))");

    QList<TorrentResult> results;
    for (const pugi::xml_node entry : feed.children("entry")) {
        const QString title = QString::fromUtf8(entry.child_value("title")).trimmed();
        const QString entryId = QString::fromUtf8(entry.child_value("id")).trimmed();
        if (title.isEmpty()) {
            continue;
        }

        // Skip navigation subsection entries ("Authors", "Subjects", "Bookshelves").
        bool isSubsection = false;
        QString detailUrl;
        QString epubUrl;
        QString posterUrl;
        for (const pugi::xml_node link : entry.children("link")) {
            const QString rel = QString::fromUtf8(link.attribute("rel").as_string()).trimmed().toLower();
            const QString type = QString::fromUtf8(link.attribute("type").as_string()).trimmed().toLower();
            const QString href = QString::fromUtf8(link.attribute("href").as_string()).trimmed();
            if (rel == QLatin1String("subsection")) {
                isSubsection = true;
                break;
            }
            if (href.isEmpty()) {
                continue;
            }
            if (rel.contains(QLatin1String("acquisition")) && type.contains(QLatin1String("epub")) &&
                epubUrl.isEmpty()) {
                epubUrl = provider_utils::resolveUrl(base, href);
            } else if ((rel == QLatin1String("alternate") || type.contains(QLatin1String("text/html"))) &&
                       detailUrl.isEmpty()) {
                detailUrl = provider_utils::resolveUrl(base, href);
            } else if ((rel.contains(QLatin1String("image")) || rel.contains(QLatin1String("thumbnail"))) &&
                       posterUrl.isEmpty() && !href.startsWith(QLatin1String("data:"))) {
                posterUrl = provider_utils::resolveUrl(base, href);
            }
        }
        if (isSubsection) {
            continue;
        }

        std::string bookIdCap;
        QString bookId;
        if (RE2::PartialMatch(entryId.toStdString(), kBookIdRe, &bookIdCap)) {
            bookId = QString::fromStdString(bookIdCap);
        } else if (RE2::PartialMatch(detailUrl.toStdString(), kBookIdRe, &bookIdCap)) {
            bookId = QString::fromStdString(bookIdCap);
        }
        if (bookId.isEmpty() && detailUrl.isEmpty()) {
            continue;
        }

        if (detailUrl.isEmpty() && !bookId.isEmpty()) {
            detailUrl = base + QStringLiteral("/ebooks/") + bookId;
        }
        if (epubUrl.isEmpty() && !bookId.isEmpty()) {
            epubUrl = base + QStringLiteral("/ebooks/%1.epub3.images").arg(bookId);
        }

        const QString author = QString::fromUtf8(entry.child("author").child_value("name")).trimmed();
        const QString content = QString::fromUtf8(entry.child_value("content")).trimmed();

        TorrentResult item;
        item.id = QStringLiteral("gutenberg:") + (!bookId.isEmpty() ? bookId : detailUrl);
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = author.isEmpty() ? title : QStringLiteral("%1 — %2 [EPUB]").arg(title, author);
        item.detailUrl = detailUrl;
        item.torrentDownloadUrl = epubUrl;
        item.isDirectDownload = true;
        item.posterUrl = posterUrl;
        item.category = Category::Books;
        item.version = QStringLiteral("EPUB");
        item.versionSortKey = ReleaseMetadataParser::buildVersionSortKey(item.version);
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(QString::fromUtf8(entry.child_value("updated")));
        item.overview = !content.isEmpty() ? content : author;

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Public Domain"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("Direct"));
        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("EPUB"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

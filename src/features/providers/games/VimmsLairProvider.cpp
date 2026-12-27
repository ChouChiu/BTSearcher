// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/games/VimmsLairProvider.h"

#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QUrlQuery>

#include <utility>

namespace btsearcher {

QString VimmsLairProvider::id() const {
    return QString::fromLatin1(kId);
}

QString VimmsLairProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString VimmsLairProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> VimmsLairProvider::supportedCategories() const {
    return {Category::All, Category::Games};
}

bool VimmsLairProvider::requiresAuth() const {
    return false;
}

QUrl VimmsLairProvider::connectivityCheckUrl(const SiteConfig& config) const {
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    return QUrl(base + QStringLiteral("/vault/?p=list&q=mario"));
}

QUrl VimmsLairProvider::buildSearchUrl(const SearchQuery& query, const QString& baseUrl) {
    const QString term = provider_utils::selectAsciiSearchTerm(query, 2);
    if (term.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QUrl url(base + QStringLiteral("/vault/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("p"), QStringLiteral("list"));
    q.addQueryItem(QStringLiteral("q"), term);
    url.setQuery(q);
    return url;
}

void VimmsLairProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                               SearchCallback callback) {
    if (!callback) {
        return;
    }
    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const QUrl url = buildSearchUrl(query, base);
    if (!url.isValid()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QStringLiteral("/vault/"));
    http.get(url, options, context, [base, cb = std::move(callback)](const std::expected<HttpResponse, QString>& res) {
        if (!res.has_value()) {
            cb(std::unexpected(QStringLiteral("Vimm's Lair request failed: %1").arg(res.error())));
            return;
        }
        if (!res->isSuccess()) {
            cb(std::unexpected(provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *res)));
            return;
        }
        cb(parseSearchHtml(res->body, base));
    });
}

void VimmsLairProvider::resolveDetails(const TorrentResult& item, const SiteConfig&, HttpClient&, QObject*,
                                       DetailCallback callback) {
    if (callback) {
        callback(item);
    }
}

std::expected<QList<TorrentResult>, QString> VimmsLairProvider::parseSearchHtml(const QByteArray& html,
                                                                                const QString& baseUrl) {
    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QStringLiteral("Failed to parse Vimm's Lair HTML"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const HtmlNode& row : doc.select(QStringLiteral("table.hovertable tr"))) {
        const QList<HtmlNode> cells = row.select(QStringLiteral("td"));
        if (cells.size() < 2) {
            continue;
        }

        const QString system = cells.at(0).trimmedText();
        const HtmlNode titleLink = cells.at(1).selectFirst(QStringLiteral(R"(a[href*="/vault/"])"));
        if (!titleLink.isValid()) {
            continue;
        }

        const QString title = titleLink.trimmedText();
        const QString href = titleLink.attr(QStringLiteral("href")).trimmed();
        if (title.isEmpty() || href.isEmpty()) {
            continue;
        }

        TorrentResult item;
        item.id = QStringLiteral("vimms_lair:") + href;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = system.isEmpty() ? title : QStringLiteral("[%1] %2").arg(system, title);
        item.detailUrl = provider_utils::resolveUrl(base, href);
        item.isDirectDownload = true;
        item.category = Category::Games;

        provider_utils::appendUniqueTag(item.extraTags, QStringLiteral("ROM"));
        if (!system.isEmpty()) {
            provider_utils::appendUniqueTag(item.extraTags, system);
        }
        if (cells.size() >= 3) {
            if (const HtmlNode flag = cells.at(2).selectFirst(QStringLiteral("img[title]")); flag.isValid()) {
                provider_utils::appendUniqueTag(item.extraTags, flag.attr(QStringLiteral("title")));
            } else {
                provider_utils::appendUniqueTag(item.extraTags, cells.at(2).trimmedText());
            }
        }
        if (cells.size() >= 4) {
            const QString ver = cells.at(3).trimmedText();
            if (!ver.isEmpty() && ver != QLatin1String("-")) {
                item.version = ver;
            }
        }
        if (cells.size() >= 5) {
            provider_utils::appendUniqueTag(item.extraTags, cells.at(4).trimmedText());
        }

        results.append(std::move(item));
        if (results.size() >= 50) {
            break;
        }
    }

    return results;
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/tv/ShowRssProvider.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "features/providers/common/ProviderUtils.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMutexLocker>

#include <pugixml.hpp>
#include <re2/re2.h>

#include <algorithm>
#include <string>
#include <utility>

namespace btsearcher {
namespace {

constexpr qint64 kShowIndexTtlSecs = 60LL * 60LL;

QString normalizeForShowMatch(const QString& text) {
    QString out;
    out.reserve(text.size());
    bool lastSpace = true;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber()) {
            out.append(ch);
            lastSpace = false;
        } else if (!lastSpace) {
            out.append(QLatin1Char(' '));
            lastSpace = true;
        }
    }
    return out.trimmed();
}

QString stripEpisodeAndQualityNoise(const QString& raw) {
    static const RE2 kNoiseRe(
        R"((?i)\b(?:s\d{1,2}e\d{1,2}|s\d{1,2}|\d{1,2}x\d{1,2}|2160p|1080p|720p|480p|hdtv|web-?dl|webrip)\b.*$)");
    std::string cleaned = raw.toStdString();
    RE2::Replace(&cleaned, kNoiseRe, "");
    return normalizeForShowMatch(QString::fromStdString(cleaned));
}

QString readNamespacedChild(const pugi::xml_node& parent, const char* fullName, const char* localSuffix) {
    if (const pugi::xml_node direct = parent.child(fullName)) {
        return QString::fromUtf8(direct.child_value()).trimmed();
    }
    const QLatin1String suffix(localSuffix);
    for (const pugi::xml_node child : parent.children()) {
        const QString name = QString::fromUtf8(child.name());
        if (name == suffix || name.endsWith(QLatin1Char(':') + suffix)) {
            return QString::fromUtf8(child.child_value()).trimmed();
        }
    }
    return {};
}

void fetchMatchedShows(const QStringList& showIds, const QString& base, int maxResults, const RequestOptions& options,
                       HttpClient& http, QObject* context, SearchCallback callback) {
    if (showIds.isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    struct BatchState {
        int remaining = 0;
        QList<TorrentResult> combined;
        QString firstError;
    };
    auto state = std::make_shared<BatchState>();
    state->remaining = static_cast<int>(showIds.size());
    auto sharedCb = std::make_shared<SearchCallback>(std::move(callback));

    for (const QString& showId : showIds) {
        const QUrl feedUrl = ShowRssProvider::buildShowFeedUrl(showId, base);
        http.get(feedUrl, options, context,
                 [base, maxResults, state, sharedCb](std::expected<HttpResponse, QString> feedResp) {
                     if (feedResp && feedResp->isSuccess()) {
                         if (auto parsed = ShowRssProvider::parseShowRssXml(feedResp->body, base); parsed.has_value()) {
                             state->combined.append(*parsed);
                         } else if (state->firstError.isEmpty()) {
                             state->firstError = parsed.error();
                         }
                     } else if (state->firstError.isEmpty()) {
                         state->firstError = feedResp
                                                 ? provider_utils::formatHttpError(
                                                       QString::fromLatin1(ShowRssProvider::kDisplayName), *feedResp)
                                                 : feedResp.error();
                     }

                     --state->remaining;
                     if (state->remaining <= 0) {
                         if (state->combined.isEmpty() && !state->firstError.isEmpty()) {
                             (*sharedCb)(std::unexpected(state->firstError));
                             return;
                         }
                         if (maxResults > 0 && state->combined.size() > maxResults) {
                             state->combined.resize(maxResults);
                         }
                         (*sharedCb)(std::move(state->combined));
                     }
                 });
    }
}

} // namespace

ShowRssProvider::ShowRssProvider() : m_indexCache(std::make_shared<ShowIndexCache>()) {}

QString ShowRssProvider::id() const {
    return QString::fromLatin1(kId);
}

QString ShowRssProvider::displayName() const {
    return QString::fromLatin1(kDisplayName);
}

QString ShowRssProvider::defaultBaseUrl() const {
    return QString::fromLatin1(kDefaultBaseUrl);
}

QList<Category> ShowRssProvider::supportedCategories() const {
    return {Category::MoviesTV};
}

QUrl ShowRssProvider::connectivityCheckUrl(const SiteConfig& config) const {
    return buildBrowseUrl(config.effectiveBaseUrl());
}

QUrl ShowRssProvider::buildBrowseUrl(const QString& baseUrl) {
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    return QUrl(base + QStringLiteral("/browse"));
}

QUrl ShowRssProvider::buildShowFeedUrl(const QString& showId, const QString& baseUrl) {
    const QString trimmed = showId.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    return QUrl(base + QStringLiteral("/show/") + trimmed + QStringLiteral(".rss"));
}

std::expected<QList<ShowRssProvider::ShowEntry>, QString> ShowRssProvider::parseShowIndexHtml(const QByteArray& html) {
    if (html.trimmed().isEmpty()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Empty HTML response from showRSS"));
    }

    const HtmlDocument doc = HtmlDocument::parse(html);
    if (!doc.isValid()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Failed to parse showRSS HTML"));
    }

    HtmlNode select = doc.findById(QStringLiteral("showselector"));
    if (!select.isValid()) {
        select = doc.findFirstByTag(QStringLiteral("select"));
    }
    if (!select.isValid()) {
        return QList<ShowEntry>{};
    }

    QList<ShowEntry> shows;
    for (const HtmlNode& opt : select.findByTag(QStringLiteral("option"))) {
        const QString val = opt.attr(QStringLiteral("value")).trimmed();
        const QString name = decodeHtmlEntities(opt.trimmedText().simplified());
        bool idOk = false;
        const int numId = val.toInt(&idOk);
        if (!idOk || numId <= 0 || name.isEmpty()) {
            continue;
        }
        shows.append(ShowEntry{val, name});
    }
    return shows;
}

QStringList ShowRssProvider::findMatchingShowIds(const QList<ShowEntry>& shows, const SearchQuery& query,
                                                 int maxShows) {
    QStringList candidateTerms;
    const auto addTerm = [&candidateTerms](const QString& raw) {
        const QString norm = stripEpisodeAndQualityNoise(raw);
        if (norm.size() >= 2 && !candidateTerms.contains(norm)) {
            candidateTerms.append(norm);
        }
    };

    addTerm(query.queryText());
    if (query.metadata.has_value()) {
        addTerm(query.metadata->title);
        addTerm(query.metadata->originalTitle);
        for (const QString& alias : query.metadata->searchAliases) {
            addTerm(alias);
        }
    }
    if (candidateTerms.isEmpty()) {
        return {};
    }

    struct ScoredShow {
        QString id;
        int score = 0;
    };
    QList<ScoredShow> scored;

    for (const ShowEntry& show : shows) {
        const QString normName = normalizeForShowMatch(show.name);
        if (normName.isEmpty()) {
            continue;
        }

        int bestScore = 0;
        for (const QString& term : candidateTerms) {
            if (normName == term) {
                bestScore = std::max(bestScore, 100);
            } else if (normName.startsWith(term + QLatin1Char(' ')) || normName.startsWith(term)) {
                bestScore = std::max(bestScore, 80);
            } else if (normName.contains(term)) {
                bestScore = std::max(bestScore, 60);
            } else {
                const QStringList tokens = term.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                if (tokens.size() >= 2) {
                    bool allIn = true;
                    for (const QString& tok : tokens) {
                        if (!normName.contains(tok)) {
                            allIn = false;
                            break;
                        }
                    }
                    if (allIn) {
                        bestScore = std::max(bestScore, 45);
                    }
                }
            }
        }

        if (bestScore > 0) {
            scored.append(ScoredShow{show.id, bestScore});
        }
    }

    std::ranges::stable_sort(scored, [](const ScoredShow& a, const ScoredShow& b) { return a.score > b.score; });

    QStringList ids;
    const int limit = maxShows > 0 ? maxShows : 3;
    for (const ScoredShow& s : scored) {
        if (!ids.contains(s.id)) {
            ids.append(s.id);
            if (ids.size() >= limit) {
                break;
            }
        }
    }
    return ids;
}

void ShowRssProvider::search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                             SearchCallback callback) {
    if (!callback) {
        return;
    }

    if (query.queryText().trimmed().isEmpty()) {
        callback(QList<TorrentResult>{});
        return;
    }

    const QString base = provider_utils::normalizeBaseUrl(config.effectiveBaseUrl(), defaultBaseUrl());
    const RequestOptions options = provider_utils::buildRequestOptions(config, base + QLatin1Char('/'));
    const int maxResults = query.maxResultsPerProvider;
    const qint64 nowEpoch = QDateTime::currentSecsSinceEpoch();

    {
        QMutexLocker lock(&m_indexCache->mutex);
        const auto it = m_indexCache->byBaseUrl.constFind(base);
        if (it != m_indexCache->byBaseUrl.cend() && (nowEpoch - it->fetchedEpochSecs) < kShowIndexTtlSecs) {
            const QStringList showIds = findMatchingShowIds(it->shows, query, 3);
            lock.unlock();
            fetchMatchedShows(showIds, base, maxResults, options, http, context, std::move(callback));
            return;
        }
    }

    const QUrl browseUrl = buildBrowseUrl(base);
    auto cache = m_indexCache;
    auto sharedCb = std::make_shared<SearchCallback>(std::move(callback));

    http.get(browseUrl, options, context,
             [base, query, maxResults, options, &http, context, cache = std::move(cache),
              sharedCb](std::expected<HttpResponse, QString> response) {
                 if (!response) {
                     (*sharedCb)(std::unexpected(response.error()));
                     return;
                 }
                 if (!response->isSuccess()) {
                     (*sharedCb)(std::unexpected(
                         provider_utils::formatHttpError(QString::fromLatin1(kDisplayName), *response)));
                     return;
                 }
                 auto shows = parseShowIndexHtml(response->body);
                 if (!shows) {
                     (*sharedCb)(std::unexpected(shows.error()));
                     return;
                 }
                 {
                     QMutexLocker lock(&cache->mutex);
                     cache->byBaseUrl.insert(base, CachedIndex{QDateTime::currentSecsSinceEpoch(), *shows});
                 }
                 const QStringList showIds = findMatchingShowIds(*shows, query, 3);
                 fetchMatchedShows(showIds, base, maxResults, options, http, context, std::move(*sharedCb));
             });
}

std::expected<QList<TorrentResult>, QString> ShowRssProvider::parseShowRssXml(const QByteArray& xml,
                                                                              const QString& baseUrl) {
    if (xml.trimmed().isEmpty()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::Providers", "Empty RSS response from showRSS"));
    }

    pugi::xml_document doc;
    const pugi::xml_parse_result parseRes = doc.load_buffer(xml.constData(), static_cast<std::size_t>(xml.size()));
    if (!parseRes) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Failed to parse showRSS RSS XML: %1")
                .arg(QString::fromUtf8(parseRes.description())));
    }

    const pugi::xml_node channel = doc.child("rss").child("channel");
    if (!channel) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::Providers", "Invalid showRSS RSS XML: missing <channel>"));
    }

    const QString base = provider_utils::normalizeBaseUrl(baseUrl, QString::fromLatin1(kDefaultBaseUrl));
    QList<TorrentResult> results;

    for (const pugi::xml_node itemNode : channel.children("item")) {
        const QString rawTitle = decodeHtmlEntities(readNamespacedChild(itemNode, "tv:raw_title", "raw_title"));
        const QString shortTitle = decodeHtmlEntities(QString::fromUtf8(itemNode.child_value("title")).trimmed());
        const QString title = !rawTitle.isEmpty() ? rawTitle : shortTitle;
        if (title.isEmpty()) {
            continue;
        }

        const QString link = decodeHtmlEntities(QString::fromUtf8(itemNode.child_value("link")).trimmed());
        const QString description = QString::fromUtf8(itemNode.child_value("description")).trimmed();
        const QString guid = QString::fromUtf8(itemNode.child_value("guid")).trimmed();
        const QString pubDate = QString::fromUtf8(itemNode.child_value("pubDate")).trimmed();
        const QString showId = readNamespacedChild(itemNode, "tv:show_id", "show_id");
        const QString showName = decodeHtmlEntities(readNamespacedChild(itemNode, "tv:show_name", "show_name"));

        QString magnetUri;
        if (link.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) {
            magnetUri = link;
        } else {
            magnetUri = provider_utils::extractMagnetFromText(description);
        }
        const QString infoHash = extractInfoHashFromMagnet(magnetUri);
        if (magnetUri.isEmpty() && infoHash.isEmpty()) {
            continue;
        }

        QString idKey = title;
        if (!infoHash.isEmpty()) {
            idKey = infoHash;
        } else if (!guid.isEmpty()) {
            idKey = guid;
        }

        TorrentResult item;
        item.id = QStringLiteral("showrss:") + idKey;
        item.providerId = QString::fromLatin1(kId);
        item.providerName = QString::fromLatin1(kDisplayName);
        item.title = title;
        item.magnetUri = magnetUri;
        item.infoHash = infoHash;
        item.detailUrl =
            !showId.isEmpty() ? (base + QStringLiteral("/browse/") + showId) : (base + QStringLiteral("/browse"));
        item.category = Category::MoviesTV;
        item.uploadTime = provider_utils::parseRfc2822OrIsoUtc(pubDate);
        if (!showName.isEmpty()) {
            item.overview = showName;
        }

        appendUniqueCaseInsensitive(item.extraTags, QStringLiteral("TV"));
        ReleaseMetadataParser::enrich(item);
        results.append(std::move(item));
    }

    return results;
}

} // namespace btsearcher

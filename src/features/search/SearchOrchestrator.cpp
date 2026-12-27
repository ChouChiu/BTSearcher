// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchOrchestrator.h"

#include "features/metadata/ReleaseMetadataParser.h"

#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <utility>

namespace btsearcher {
namespace {

bool isProviderCompatibleWithCategory(const ISiteProvider& provider, Category category) {
    if (category == Category::All) {
        return true;
    }
    const QList<Category> supported = provider.supportedCategories();
    return supported.isEmpty() || supported.contains(Category::All) || supported.contains(category);
}

void enrichResultItem(TorrentResult& item, const QString& providerId, const QString& providerName,
                      const std::optional<MetadataInfo>& metadata) {
    if (item.providerId.isEmpty()) {
        item.providerId = providerId;
    }
    if (item.providerName.isEmpty()) {
        item.providerName = providerName;
    }

    ReleaseMetadataParser::enrich(item);

    if (metadata.has_value()) {
        if (item.rating < 0.0 && metadata->rating >= 0.0) {
            item.rating = metadata->rating;
        }
        if (item.imdbId.isEmpty() && !metadata->imdbId.isEmpty()) {
            item.imdbId = metadata->imdbId;
        }
        if (item.tmdbId.isEmpty() && !metadata->tmdbId.isEmpty()) {
            item.tmdbId = metadata->tmdbId;
        }
        if (item.bangumiId.isEmpty() && !metadata->bangumiId.isEmpty()) {
            item.bangumiId = metadata->bangumiId;
        }
        if (item.anilistId.isEmpty() && !metadata->anilistId.isEmpty()) {
            item.anilistId = metadata->anilistId;
        }
        if (item.vndbId.isEmpty() && !metadata->vndbId.isEmpty()) {
            item.vndbId = metadata->vndbId;
        }
        if (item.posterUrl.isEmpty() && !metadata->posterUrl.isEmpty()) {
            item.posterUrl = metadata->posterUrl;
        }
        if (item.overview.isEmpty() && !metadata->overview.isEmpty()) {
            item.overview = metadata->overview;
        }
    }

    if (item.infoHash.trimmed().isEmpty() && !item.magnetUri.trimmed().isEmpty()) {
        static const QRegularExpression kBtihRe(QStringLiteral(R"(xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))"),
                                                QRegularExpression::CaseInsensitiveOption);
        if (const auto m = kBtihRe.match(item.magnetUri); m.hasMatch()) {
            item.infoHash = m.captured(1);
        }
    }
    if (!item.infoHash.trimmed().isEmpty()) {
        item.infoHash = normalizeInfoHash(item.infoHash);
    }

    if (item.magnetUri.isEmpty() && !item.infoHash.isEmpty()) {
        item.magnetUri = buildMagnetUri(item.infoHash, item.title);
    }

    if (item.id.isEmpty()) {
        QString key = item.title;
        if (!item.infoHash.isEmpty()) {
            key = item.infoHash.toLower();
        } else if (!item.detailUrl.isEmpty()) {
            key = item.detailUrl;
        }
        item.id = item.providerId + QLatin1Char(':') + key;
    }
}

bool isCjkChar(QChar ch) noexcept {
    const ushort code = ch.unicode();
    return (code >= 0x4E00 && code <= 0x9FFF) || (code >= 0x3400 && code <= 0x4DBF) ||
           (code >= 0x3040 && code <= 0x309F) || (code >= 0x30A0 && code <= 0x30FF) ||
           (code >= 0xAC00 && code <= 0xD7AF);
}

QString normalizeRelevanceText(const QString& text) {
    QString out;
    out.reserve(text.size());
    bool lastWasSpace = true;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber() || isCjkChar(ch)) {
            out.append(ch);
            lastWasSpace = false;
        } else if (!lastWasSpace) {
            out.append(QLatin1Char(' '));
            lastWasSpace = true;
        }
    }
    return out.trimmed();
}

QString extractCjkOnly(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        if (isCjkChar(ch)) {
            out.append(ch);
        }
    }
    return out;
}

QStringList extractLatinTokens(const QString& normalizedText) {
    static const QRegularExpression kLatinTokenRe(QStringLiteral(R"([a-z0-9]{2,})"));
    QStringList tokens;
    auto it = kLatinTokenRe.globalMatch(normalizedText);
    while (it.hasNext()) {
        tokens.append(it.next().captured(0));
    }
    return tokens;
}

bool isStopWord(const QString& token) {
    static const QSet<QString> kStopWords = {
        QStringLiteral("the"), QStringLiteral("of"), QStringLiteral("in"),   QStringLiteral("to"),
        QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("for"),  QStringLiteral("on"),
        QStringLiteral("at"),  QStringLiteral("by"), QStringLiteral("with"), QStringLiteral("is"),
        QStringLiteral("it"),  QStringLiteral("an"), QStringLiteral("no"),   QStringLiteral("ni"),
        QStringLiteral("wa"),  QStringLiteral("ga"), QStringLiteral("mo"),
    };
    return kStopWords.contains(token);
}

void appendCandidateIfValid(QStringList& candidates, const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    if (const ParsedMetadataId parsed = MetadataIdParser::parse(trimmed);
        parsed.isValid() && parsed.rawMatch.trimmed().compare(trimmed, Qt::CaseInsensitive) == 0) {
        return;
    }
    for (const QString& existing : candidates) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    candidates.append(trimmed);
}

QString stripIsbnDecorators(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text.toUpper()) {
        if (ch.isDigit() || ch == QLatin1Char('X')) {
            out.append(ch);
        }
    }
    return out;
}

double scoreCjkCandidate(const QString& candCjk, const QString& titleCjk) {
    if (candCjk.size() < 2 || titleCjk.size() < 2) {
        return 0.0;
    }
    if (titleCjk.contains(candCjk)) {
        return 95.0;
    }
    if (candCjk.size() < 3) {
        return 0.0;
    }

    const qsizetype totalBigrams = candCjk.size() - 1;
    qsizetype matchedBigrams = 0;
    for (qsizetype i = 0; i < totalBigrams; ++i) {
        if (titleCjk.contains(candCjk.mid(i, 2))) {
            ++matchedBigrams;
        }
    }
    const double bigramRatio = static_cast<double>(matchedBigrams) / static_cast<double>(totalBigrams);
    if (bigramRatio >= 0.6) {
        return 65.0 + (25.0 * bigramRatio);
    }

    for (qsizetype i = 0; i + 3 <= candCjk.size(); ++i) {
        if (titleCjk.contains(candCjk.mid(i, 3))) {
            return 70.0;
        }
    }
    return 0.0;
}

double scoreLatinCandidate(const QString& normCand, const QString& normTitle, const QSet<QString>& titleTokenSet) {
    const QStringList allTokens = extractLatinTokens(normCand);
    if (allTokens.isEmpty()) {
        return 0.0;
    }

    QStringList distinctive;
    distinctive.reserve(allTokens.size());
    for (const QString& tok : allTokens) {
        if (!isStopWord(tok) && !distinctive.contains(tok)) {
            distinctive.append(tok);
        }
    }
    if (distinctive.isEmpty()) {
        distinctive = allTokens;
    }

    double best = 0.0;
    const QString phrase = allTokens.join(QLatin1Char(' '));
    if (allTokens.size() >= 2 && normTitle.contains(phrase)) {
        best = 95.0;
    }

    int matchedCount = 0;
    for (const QString& tok : distinctive) {
        const bool exactMatch = titleTokenSet.contains(tok);
        const bool compoundMatch = !exactMatch && tok.size() >= 4 && normTitle.contains(tok);
        if (exactMatch || compoundMatch) {
            ++matchedCount;
        }
    }

    if (matchedCount == distinctive.size()) {
        best = std::max(best, 85.0);
    } else if (distinctive.size() >= 3) {
        const auto required = static_cast<int>(std::ceil(static_cast<double>(distinctive.size()) * 0.6));
        if (matchedCount >= required) {
            const double ratio = static_cast<double>(matchedCount) / static_cast<double>(distinctive.size());
            best = std::max(best, 60.0 + (20.0 * ratio));
        }
    }

    return best;
}

bool looksLikeHtmlDocument(const HttpResponse& response) {
    const QByteArray contentType = response.header("content-type").toLower();
    const QByteArray prefix = response.body.left(512).trimmed().toLower();
    const bool htmlBody = prefix.startsWith("<!doctype html") || prefix.startsWith("<html") || prefix.contains("<html");
    if (contentType.contains("text/html") && htmlBody) {
        return true;
    }
    // Bencoded .torrent files always start with 'd' (dictionary).
    if (!prefix.isEmpty() && prefix.at(0) != 'd' && htmlBody) {
        return true;
    }
    return false;
}

} // namespace

SearchOrchestrator::SearchOrchestrator(HttpClient& http, MetadataResolver& metadataResolver, QObject* parent)
    : QObject(parent), m_http(http), m_metadataResolver(metadataResolver) {}

SearchOrchestrator::~SearchOrchestrator() {
    resetInFlight(false);
}

void SearchOrchestrator::setProviders(std::vector<std::shared_ptr<ISiteProvider>> providers) {
    m_providers = std::move(providers);
}

const std::vector<std::shared_ptr<ISiteProvider>>& SearchOrchestrator::providers() const {
    return m_providers;
}

std::shared_ptr<ISiteProvider> SearchOrchestrator::findProvider(const QString& providerId) const {
    for (const auto& provider : m_providers) {
        if (provider && provider->id() == providerId) {
            return provider;
        }
    }
    return nullptr;
}

bool SearchOrchestrator::isSearching() const noexcept {
    return m_searching;
}

void SearchOrchestrator::resetInFlight(bool emitFinishedSignal) {
    const bool wasSearching = m_searching;
    const int finishedTotal = m_totalResults;

    ++m_generation;
    m_searching = false;
    m_pendingProviders = 0;

    if (m_searchContext) {
        QObject* oldContext = m_searchContext.data();
        m_searchContext.clear();
        delete oldContext;
    }

    if (emitFinishedSignal && wasSearching) {
        emit searchFinished(finishedTotal);
    }
}

void SearchOrchestrator::cancelSearch() {
    resetInFlight(true);
}

void SearchOrchestrator::startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds,
                                     const AppSettings& settings) {
    resetInFlight(false);

    const QString trimmedQuery = rawQuery.trimmed();
    ++m_generation;
    const quint64 gen = m_generation;
    m_searchContext = new QObject(this);
    m_searching = true;
    m_pendingProviders = 0;
    m_totalResults = 0;

    emit searchStarted(trimmedQuery);

    if (trimmedQuery.isEmpty()) {
        m_searching = false;
        emit searchFinished(0);
        return;
    }

    const int maxPerProvider = settings.maxResultsPerProvider > 0 ? settings.maxResultsPerProvider : 50;

    const ParsedMetadataId parsed = MetadataIdParser::parse(trimmedQuery);
    if (parsed.isValid()) {
        emit metadataDetected(parsed);
        emit metadataResolving(parsed);

        m_metadataResolver.resolve(parsed, settings.tmdbApiKey, settings.omdbApiKey, m_searchContext.data(),
                                   [this, gen, trimmedQuery, parsed, category, selectedProviderIds, settings,
                                    maxPerProvider](std::expected<MetadataInfo, QString> resolved) {
                                       if (gen != m_generation || !m_searching) {
                                           return;
                                       }

                                       SearchQuery query;
                                       query.rawQuery = trimmedQuery;
                                       query.category = category;
                                       query.enabledProviderIds = selectedProviderIds;
                                       query.maxResultsPerProvider = maxPerProvider;

                                       if (resolved.has_value()) {
                                           const MetadataInfo& info = *resolved;
                                           emit metadataResolved(info);
                                           query.metadata = info;

                                           const QString primaryTitle = info.title.trimmed();
                                           const QString origTitle = info.originalTitle.trimmed();
                                           if (!primaryTitle.isEmpty()) {
                                               query.effectiveQuery = primaryTitle;
                                           } else if (!origTitle.isEmpty()) {
                                               query.effectiveQuery = origTitle;
                                           } else {
                                               query.effectiveQuery = parsed.normalizedId;
                                           }
                                       } else {
                                           emit metadataWarning(resolved.error());
                                           query.metadata = buildFallbackMetadata(parsed);
                                           query.effectiveQuery = parsed.normalizedId;
                                       }

                                       dispatchToProviders(gen, query, settings);
                                   });
        return;
    }

    SearchQuery query;
    query.rawQuery = trimmedQuery;
    query.effectiveQuery = trimmedQuery;
    query.category = category;
    query.enabledProviderIds = selectedProviderIds;
    query.maxResultsPerProvider = maxPerProvider;

    dispatchToProviders(gen, query, settings);
}

void SearchOrchestrator::dispatchToProviders(quint64 generation, const SearchQuery& query,
                                             const AppSettings& settings) {
    if (generation != m_generation || !m_searching) {
        return;
    }

    QSet<QString> selectedSet;
    for (const QString& id : query.enabledProviderIds) {
        const QString trimmed = id.trimmed();
        if (!trimmed.isEmpty()) {
            selectedSet.insert(trimmed);
        }
    }

    struct DispatchEntry {
        std::shared_ptr<ISiteProvider> provider;
        SiteConfig config;
    };
    std::vector<DispatchEntry> eligible;
    eligible.reserve(m_providers.size());

    for (const auto& provider : m_providers) {
        if (!provider) {
            continue;
        }
        if (!selectedSet.isEmpty() && !selectedSet.contains(provider->id())) {
            continue;
        }

        bool foundInSettings = false;
        SiteConfig config = resolveSiteConfig(provider->id(), provider.get(), settings, &foundInSettings);

        if (foundInSettings && !config.enabled) {
            continue;
        }
        if (!isProviderCompatibleWithCategory(*provider, query.category)) {
            continue;
        }

        eligible.push_back(DispatchEntry{provider, std::move(config)});
    }

    if (eligible.empty()) {
        m_searching = false;
        emit searchFinished(m_totalResults);
        return;
    }

    m_pendingProviders = static_cast<int>(eligible.size());

    for (const auto& entry : eligible) {
        if (generation != m_generation || !m_searching) {
            return;
        }

        const QString providerId = entry.provider->id();
        const QString providerName = !entry.config.displayName.trimmed().isEmpty() ? entry.config.displayName.trimmed()
                                                                                   : entry.provider->displayName();

        emit providerStatusChanged(providerId, tr("Searching..."), false);

        entry.provider->search(
            query, entry.config, m_http, m_searchContext.data(),
            [this, generation, providerId, providerName, query](std::expected<QList<TorrentResult>, QString> result) {
                if (generation != m_generation || !m_searching) {
                    return;
                }

                if (result.has_value()) {
                    QList<TorrentResult> items;
                    items.reserve(result->size());
                    for (TorrentResult& item : *result) {
                        double relevanceScore = item.relevanceScore;
                        if (!isResultRelevant(item, query, &relevanceScore)) {
                            continue;
                        }
                        item.relevanceScore = relevanceScore;
                        enrichResultItem(item, providerId, providerName, query.metadata);
                        items.append(std::move(item));
                    }
                    m_totalResults += static_cast<int>(items.size());
                    emit providerResultsReady(providerId, items);
                    emit providerStatusChanged(providerId, tr("%n result(s)", "", static_cast<int>(items.size())),
                                               false);
                } else {
                    emit providerStatusChanged(providerId, result.error(), true);
                }

                --m_pendingProviders;
                if (m_pendingProviders <= 0) {
                    m_searching = false;
                    emit searchFinished(m_totalResults);
                }
            });
    }
}

void SearchOrchestrator::resolveResultDetails(const TorrentResult& item, const AppSettings& settings, QObject* context,
                                              DetailCallback callback) {
    const auto provider = findProvider(item.providerId);
    if (!provider) {
        if (callback) {
            callback(std::unexpected(tr("Provider '%1' is not available").arg(item.providerId)));
        }
        return;
    }

    const SiteConfig config = resolveSiteConfig(item.providerId, provider.get(), settings);
    const QString providerId = provider->id();
    const QString providerName =
        !config.displayName.trimmed().isEmpty() ? config.displayName.trimmed() : provider->displayName();

    provider->resolveDetails(
        item, config, m_http, context,
        [providerId, providerName, cb = std::move(callback)](std::expected<TorrentResult, QString> resolved) mutable {
            if (!cb) {
                return;
            }
            if (resolved.has_value()) {
                enrichResultItem(*resolved, providerId, providerName, std::nullopt);
            }
            cb(std::move(resolved));
        });
}

void SearchOrchestrator::downloadTorrentFile(const TorrentResult& item, const AppSettings& settings, QObject* context,
                                             TorrentDownloadCallback callback) {
    if (!callback) {
        return;
    }

    const QUrl url(item.torrentDownloadUrl.trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        callback(std::unexpected(tr("Invalid torrent download URL")));
        return;
    }

    const auto provider = findProvider(item.providerId);
    const SiteConfig config = resolveSiteConfig(item.providerId, provider.get(), settings);

    RequestOptions options;
    options.timeoutMs = settings.requestTimeoutMs > 0 ? settings.requestTimeoutMs : 15000;
    options.proxyOverride = config.proxyOverrideOption();
    options.followRedirects = true;
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    if (!item.detailUrl.trimmed().isEmpty() && !options.headers.contains("Referer")) {
        options.headers.insert("Referer", item.detailUrl.trimmed().toUtf8());
    }

    m_http.get(
        url, options, context, [cb = std::move(callback)](std::expected<HttpResponse, QString> response) mutable {
            if (!cb) {
                return;
            }
            if (!response.has_value()) {
                cb(std::unexpected(response.error()));
                return;
            }
            if (response->isCloudflareOrBlocked) {
                cb(std::unexpected(tr("Blocked by anti-bot protection (Cloudflare/DDoS-Guard)")));
                return;
            }
            if (!response->isSuccess()) {
                const QString detail = !response->errorString.isEmpty() ? response->errorString : tr("Download failed");
                cb(std::unexpected(tr("HTTP %1: %2").arg(response->statusCode).arg(detail)));
                return;
            }
            if (response->body.isEmpty()) {
                cb(std::unexpected(tr("Downloaded .torrent file is empty")));
                return;
            }
            if (looksLikeHtmlDocument(*response)) {
                cb(std::unexpected(
                    tr("Server returned an HTML page instead of a .torrent file (authentication may be required)")));
                return;
            }
            cb(response->body);
        });
}

bool SearchOrchestrator::isResultRelevant(const TorrentResult& item, const SearchQuery& query,
                                          double* outRelevanceScore) {
    auto accept = [outRelevanceScore](double score) {
        if (outRelevanceScore != nullptr) {
            *outRelevanceScore = score;
        }
        return true;
    };

    // 1. IMDb ID direct match & conflict guard.
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        const QString expectedImdb = query.metadata->imdbId.trimmed().toLower();
        const QString itemImdb = item.imdbId.trimmed().toLower();
        if (!itemImdb.isEmpty()) {
            if (itemImdb == expectedImdb) {
                return accept(100.0);
            }
            return false;
        }
    }

    // 2. Direct ISBN match.
    if (query.metadata.has_value() && !query.metadata->isbn.trimmed().isEmpty()) {
        const QString normIsbn = stripIsbnDecorators(query.metadata->isbn);
        if (normIsbn.size() >= 10) {
            if (stripIsbnDecorators(item.title).contains(normIsbn)) {
                return accept(100.0);
            }
            for (const QString& tag : item.extraTags) {
                if (stripIsbnDecorators(tag).contains(normIsbn)) {
                    return accept(100.0);
                }
            }
        }
    }

    // 3. Collect non-ID candidate titles & aliases.
    QStringList candidates;
    appendCandidateIfValid(candidates, query.effectiveQuery);
    appendCandidateIfValid(candidates, query.rawQuery);
    if (query.metadata.has_value()) {
        appendCandidateIfValid(candidates, query.metadata->title);
        appendCandidateIfValid(candidates, query.metadata->originalTitle);
        for (const QString& alias : query.metadata->searchAliases) {
            appendCandidateIfValid(candidates, alias);
        }
    }

    if (candidates.isEmpty()) {
        if (query.metadata.has_value() && query.metadata->idType != MetadataIdType::None) {
            if (!item.imdbId.trimmed().isEmpty() && query.metadata->idType != MetadataIdType::Imdb) {
                return false;
            }
            if (!query.metadata->idValue.isEmpty() &&
                item.title.contains(query.metadata->idValue, Qt::CaseInsensitive)) {
                return accept(80.0);
            }
            if (query.metadata->idType == MetadataIdType::Imdb || query.metadata->idType == MetadataIdType::Isbn) {
                return accept(75.0);
            }
            return false;
        }
        return accept(50.0);
    }

    const QString normTitle = normalizeRelevanceText(item.title);
    if (normTitle.isEmpty()) {
        return false;
    }

    const QString titleCjk = extractCjkOnly(normTitle);
    const QStringList titleLatinTokens = extractLatinTokens(normTitle);
    const QSet<QString> titleTokenSet(titleLatinTokens.cbegin(), titleLatinTokens.cend());

    double bestScore = 0.0;
    bool hadMultiCharTerm = false;

    for (const QString& candidate : candidates) {
        const QString normCand = normalizeRelevanceText(candidate);
        if (normCand.isEmpty()) {
            continue;
        }

        const QString candCjk = extractCjkOnly(normCand);
        if (candCjk.size() >= 2) {
            hadMultiCharTerm = true;
            bestScore = std::max(bestScore, scoreCjkCandidate(candCjk, titleCjk));
        }

        const QStringList candLatin = extractLatinTokens(normCand);
        if (!candLatin.isEmpty()) {
            hadMultiCharTerm = true;
            bestScore = std::max(bestScore, scoreLatinCandidate(normCand, normTitle, titleTokenSet));
        }
    }

    if (!hadMultiCharTerm) {
        for (const QString& candidate : candidates) {
            const QString normCand = normalizeRelevanceText(candidate);
            if (!normCand.isEmpty() && normTitle.contains(normCand)) {
                bestScore = std::max(bestScore, 70.0);
            }
        }
    }

    if (bestScore > 0.0) {
        return accept(bestScore);
    }

    return false;
}

SiteConfig SearchOrchestrator::resolveSiteConfig(const QString& providerId, const ISiteProvider* provider,
                                                 const AppSettings& settings, bool* foundInSettings) {
    for (const SiteConfig& site : settings.sites) {
        if (site.id == providerId) {
            if (foundInSettings != nullptr) {
                *foundInSettings = true;
            }
            return site;
        }
    }
    for (const SiteConfig& site : settings.torznabSites) {
        if (site.id == providerId) {
            if (foundInSettings != nullptr) {
                *foundInSettings = true;
            }
            return site;
        }
    }

    if (foundInSettings != nullptr) {
        *foundInSettings = false;
    }

    SiteConfig fallback;
    fallback.id = providerId;
    if (provider != nullptr) {
        fallback.displayName = provider->displayName();
        fallback.defaultBaseUrl = provider->defaultBaseUrl();
        fallback.requiresAuth = provider->requiresAuth();
    }
    fallback.enabled = true;
    return fallback;
}

MetadataInfo SearchOrchestrator::buildFallbackMetadata(const ParsedMetadataId& parsed) {
    MetadataInfo info;
    info.idType = parsed.type;
    info.idValue = parsed.normalizedId;
    switch (parsed.type) {
    case MetadataIdType::Imdb:
        info.imdbId = parsed.normalizedId;
        break;
    case MetadataIdType::TmdbMovie:
    case MetadataIdType::TmdbTv:
        info.tmdbId = parsed.normalizedId;
        break;
    case MetadataIdType::Isbn:
        info.isbn = parsed.normalizedId;
        break;
    case MetadataIdType::SteamAppId:
        info.steamAppId = parsed.normalizedId;
        break;
    case MetadataIdType::Bangumi:
        info.bangumiId = parsed.normalizedId;
        break;
    case MetadataIdType::AniList:
        info.anilistId = parsed.normalizedId;
        break;
    case MetadataIdType::Vndb:
        info.vndbId = parsed.normalizedId;
        break;
    case MetadataIdType::None:
        break;
    }
    return info;
}

} // namespace btsearcher

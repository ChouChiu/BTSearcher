// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/metadata/MetadataIdParser.h"
#include "features/metadata/MetadataResolver.h"
#include "features/providers/ISiteProvider.h"
#include "shared/domain/Category.h"
#include "shared/domain/MetadataInfo.h"
#include "shared/domain/SearchQuery.h"
#include "shared/domain/SiteConfig.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HttpClient.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtTypes>

#include <expected>
#include <functional>
#include <memory>
#include <vector>

namespace btsearcher {

class SearchOrchestrator : public QObject {
    Q_OBJECT

public:
    using TorrentDownloadCallback = std::function<void(std::expected<QByteArray, QString>)>;

    SearchOrchestrator(HttpClient& http, MetadataResolver& metadataResolver, QObject* parent = nullptr);
    ~SearchOrchestrator() override;

    void setProviders(std::vector<std::shared_ptr<ISiteProvider>> providers);
    [[nodiscard]] const std::vector<std::shared_ptr<ISiteProvider>>& providers() const;
    [[nodiscard]] std::shared_ptr<ISiteProvider> findProvider(const QString& providerId) const;

    void startSearch(const QString& rawQuery, Category category, const QStringList& selectedProviderIds,
                     const AppSettings& settings);
    void cancelSearch();
    [[nodiscard]] bool isSearching() const noexcept;

    void resolveResultDetails(const TorrentResult& item, const AppSettings& settings, QObject* context,
                              DetailCallback callback);

    void downloadTorrentFile(const TorrentResult& item, const AppSettings& settings, QObject* context,
                             TorrentDownloadCallback callback);

    [[nodiscard]] static bool isResultRelevant(const TorrentResult& item, const SearchQuery& query,
                                               double* outRelevanceScore = nullptr);

signals:
    void searchStarted(const QString& rawQuery);
    void metadataDetected(const ParsedMetadataId& id);
    void metadataResolving(const ParsedMetadataId& id);
    void metadataResolved(const MetadataInfo& info);
    void metadataWarning(const QString& message);
    void providerResultsReady(const QString& providerId, const QList<TorrentResult>& results);
    void providerStatusChanged(const QString& providerId, const QString& status, bool isError);
    void searchFinished(int totalCount);

private:
    void resetInFlight(bool emitFinishedSignal);
    void dispatchToProviders(quint64 generation, const SearchQuery& query, const AppSettings& settings);

    [[nodiscard]] static SiteConfig resolveSiteConfig(const QString& providerId, const ISiteProvider* provider,
                                                      const AppSettings& settings, bool* foundInSettings = nullptr);
    [[nodiscard]] static MetadataInfo buildFallbackMetadata(const ParsedMetadataId& parsed);

    HttpClient& m_http;
    MetadataResolver& m_metadataResolver;
    std::vector<std::shared_ptr<ISiteProvider>> m_providers;
    QPointer<QObject> m_searchContext;
    quint64 m_generation = 0;
    bool m_searching = false;
    int m_pendingProviders = 0;
    int m_totalResults = 0;
};

} // namespace btsearcher

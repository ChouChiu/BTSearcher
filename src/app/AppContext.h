// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/auth/AuthService.h"
#include "features/disclaimer/DisclaimerService.h"
#include "features/library/LibraryRepository.h"
#include "features/metadata/MetadataResolver.h"
#include "features/providers/ProviderRegistry.h"
#include "features/search/SearchOrchestrator.h"
#include "features/settings/SettingsService.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"
#include "shared/security/CredentialStore.h"
#include "shared/storage/AppDatabase.h"

#include <QList>
#include <QObject>
#include <QString>

#include <memory>

namespace btsearcher {

struct AppContextOptions {
    QString databasePath;
    QString settingsIniPath;
    QString credentialFallbackPath;
    bool forceCredentialFallback = false;
};

class AppContext : public QObject {
    Q_OBJECT

public:
    explicit AppContext(const AppContextOptions& options = {}, QObject* parent = nullptr);
    ~AppContext() override;

    AppDatabase& database();
    CredentialStore& credentialStore();
    HttpClient& httpClient();
    AuthService& authService();
    SettingsService& settingsService();
    DisclaimerService& disclaimerService();
    LibraryRepository& libraryRepository();
    MetadataResolver& metadataResolver();
    ProviderRegistry& providerRegistry();
    SearchOrchestrator& searchOrchestrator();

    [[nodiscard]] AppSettings settings() const;
    [[nodiscard]] QList<SiteConfig> allConfiguredSites() const;
    [[nodiscard]] QString initError() const;

    void applySettings(const AppSettings& settings);

signals:
    void settingsApplied(const AppSettings& settings);

private:
    [[nodiscard]] static QString defaultDataDirectory();

    AppDatabase m_database;
    CredentialStore m_credentialStore;
    std::unique_ptr<HttpClient> m_httpClient;
    std::unique_ptr<AuthService> m_authService;
    std::unique_ptr<SettingsService> m_settingsService;
    std::unique_ptr<DisclaimerService> m_disclaimerService;
    std::unique_ptr<LibraryRepository> m_libraryRepository;
    std::unique_ptr<MetadataResolver> m_metadataResolver;
    ProviderRegistry m_providerRegistry;
    std::unique_ptr<SearchOrchestrator> m_searchOrchestrator;

    AppSettings m_settings;
    QString m_initError;
};

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AppContext.h"

#include "app/ThemeManager.h"
#include "shared/logging/Logger.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace btsearcher {

AppContext::AppContext(const AppContextOptions& options, QObject* parent)
    : QObject(parent), m_settingsIniPath(options.settingsIniPath.trimmed()) {
    ThemeManager::ensureResourcesInitialized();

    const QString dataDir = defaultDataDirectory();
    const QString dbPath = !options.databasePath.trimmed().isEmpty()
                               ? options.databasePath.trimmed()
                               : QDir(dataDir).filePath(QStringLiteral("btsearcher.db"));

    if (dbPath != QLatin1String(":memory:")) {
        const QFileInfo dbInfo(dbPath);
        QDir().mkpath(dbInfo.absolutePath());
        Logger::initialize(QDir(dataDir).filePath(QStringLiteral("logs/btsearcher.log")));
    }

    if (!options.credentialFallbackPath.trimmed().isEmpty()) {
        m_credentialStore.setFallbackPath(options.credentialFallbackPath.trimmed());
    }
    if (options.forceCredentialFallback) {
        m_credentialStore.setForceFallback(true);
    }

    if (auto opened = m_database.open(dbPath); !opened.has_value()) {
        m_initError = opened.error();
        Logger::error(QStringLiteral("AppContext"), QStringLiteral("Database open failed: %1").arg(m_initError));
    }

    m_httpClient = std::make_unique<HttpClient>(this);
    m_settingsService = std::make_unique<SettingsService>(m_credentialStore, m_settingsIniPath, this);
    m_disclaimerService = std::make_unique<DisclaimerService>(m_database);
    m_libraryRepository = std::make_unique<LibraryRepository>(m_database);
    m_metadataResolver = std::make_unique<MetadataResolver>(*m_httpClient, m_database);
    m_searchOrchestrator = std::make_unique<SearchOrchestrator>(*m_httpClient, *m_metadataResolver, this);

    m_settings = m_settingsService->load();
    m_settingsService->applyProxy(*m_httpClient);
    m_providerRegistry.syncWithSettings(m_settings);
    m_searchOrchestrator->setProviders(m_providerRegistry.allProviders());
}

AppContext::~AppContext() {
    m_searchOrchestrator.reset();
    m_metadataResolver.reset();
    m_libraryRepository.reset();
    m_disclaimerService.reset();
    m_settingsService.reset();
    m_httpClient.reset();
    m_database.close();
}

AppDatabase& AppContext::database() {
    return m_database;
}

CredentialStore& AppContext::credentialStore() {
    return m_credentialStore;
}

HttpClient& AppContext::httpClient() {
    return *m_httpClient;
}

SettingsService& AppContext::settingsService() {
    return *m_settingsService;
}

DisclaimerService& AppContext::disclaimerService() {
    return *m_disclaimerService;
}

LibraryRepository& AppContext::libraryRepository() {
    return *m_libraryRepository;
}

MetadataResolver& AppContext::metadataResolver() {
    return *m_metadataResolver;
}

ProviderRegistry& AppContext::providerRegistry() {
    return m_providerRegistry;
}

SearchOrchestrator& AppContext::searchOrchestrator() {
    return *m_searchOrchestrator;
}

AppSettings AppContext::settings() const {
    return m_settings;
}

QList<SiteConfig> AppContext::allConfiguredSites() const {
    QList<SiteConfig> combined = m_settings.sites;
    combined.append(m_settings.torznabSites);
    return combined;
}

QString AppContext::initError() const {
    return m_initError;
}

QString AppContext::settingsIniPath() const {
    return m_settingsIniPath;
}

void AppContext::applySettings(const AppSettings& settings) {
    m_settingsService->save(settings);
    m_settings = m_settingsService->current();
    m_settingsService->applyProxy(*m_httpClient);
    m_providerRegistry.syncWithSettings(m_settings);
    m_searchOrchestrator->setProviders(m_providerRegistry.allProviders());
    emit settingsApplied(m_settings);
}

QString AppContext::defaultDataDirectory() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) {
        dir = QDir::home().filePath(QStringLiteral(".local/share/BTSearcher"));
    }
    QDir().mkpath(dir);
    return dir;
}

} // namespace btsearcher

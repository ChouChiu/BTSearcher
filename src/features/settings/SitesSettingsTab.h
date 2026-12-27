// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ProviderRegistry.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

class QLineEdit;
class QTableWidget;
class QToolButton;

namespace btsearcher {

class SitesSettingsTab : public QWidget {
    Q_OBJECT

public:
    SitesSettingsTab(HttpClient& httpClient, const ProviderRegistry* providerRegistry,
                     std::function<int()> timeoutMsProvider, QWidget* parent = nullptr);

    void loadSites(const QList<SiteConfig>& builtInSites, const QList<SiteConfig>& torznabSites);
    [[nodiscard]] QList<SiteConfig> collectBuiltInSites() const;
    [[nodiscard]] QList<SiteConfig> collectTorznabSites() const;

private:
    void populateBuiltInTable();
    void applySiteFilter();
    void refreshTorznabTable();
    void updateTorznabActionStates();
    void testBuiltInSiteRow(int row);
    void testAllEnabledSites();
    [[nodiscard]] SiteConfig siteConfigForRow(int row) const;
    void onAddTorznab();
    void onEditTorznab();
    void onRemoveTorznab();

    HttpClient& m_httpClient;
    const ProviderRegistry* m_providerRegistry = nullptr;
    std::function<int()> m_timeoutMsProvider;

    QList<SiteConfig> m_builtInSites;
    QList<SiteConfig> m_torznabSites;

    QLineEdit* m_filterEdit = nullptr;
    QToolButton* m_testAllButton = nullptr;
    QTableWidget* m_sitesTable = nullptr;
    QTableWidget* m_torznabTable = nullptr;
    QToolButton* m_torznabAddButton = nullptr;
    QToolButton* m_torznabEditButton = nullptr;
    QToolButton* m_torznabRemoveButton = nullptr;
};

} // namespace btsearcher

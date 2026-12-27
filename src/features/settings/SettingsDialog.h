// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ProviderRegistry.h"
#include "features/settings/SettingsService.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <QDialog>
#include <QList>
#include <QString>

class QAction;
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QToolButton;
class QWidget;

namespace btsearcher {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(SettingsService& settingsService, HttpClient& httpClient,
                            const ProviderRegistry* providerRegistry = nullptr, QWidget* parent = nullptr);
    ~SettingsDialog() override = default;

signals:
    void settingsApplied(const AppSettings& settings);
    void clearMetadataCacheRequested();
    void resetDisclaimerRequested();
    void clearHistoryRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    QWidget* buildSitesTab();
    QWidget* buildMetadataTab();
    QWidget* buildNetworkTab();
    QWidget* buildAppearanceTab();

    void loadSettingsToUi(const AppSettings& settings);
    [[nodiscard]] AppSettings collectSettingsFromUi() const;
    void applySettings();

    void populateBuiltInSitesTable(const QList<SiteConfig>& sites);
    void applySiteFilter();
    void refreshTorznabTable();
    void updateTorznabActionStates();
    void testBuiltInSiteRow(int row);
    void testAllEnabledBuiltInSites();
    [[nodiscard]] SiteConfig siteConfigForRow(int row) const;

    void onAddTorznab();
    void onEditTorznab();
    void onRemoveTorznab();
    void updateProxyFieldsEnabled();
    void updateThemeAssets();

    SettingsService& m_settingsService;
    HttpClient& m_httpClient;
    const ProviderRegistry* m_providerRegistry = nullptr;
    bool m_updatingThemeAssets = false;

    QList<SiteConfig> m_builtInSites;
    QList<SiteConfig> m_torznabSites;

    QTabWidget* m_tabs = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // Tab 1: Search Sites & Torznab
    QLineEdit* m_siteFilterEdit = nullptr;
    QAction* m_siteFilterIconAction = nullptr;
    QTableWidget* m_sitesTable = nullptr;
    QToolButton* m_testAllSitesButton = nullptr;
    QTableWidget* m_torznabTable = nullptr;
    QToolButton* m_torznabAddButton = nullptr;
    QToolButton* m_torznabEditButton = nullptr;
    QToolButton* m_torznabRemoveButton = nullptr;

    // Tab 2: Metadata APIs
    QLineEdit* m_tmdbKeyEdit = nullptr;
    QAction* m_tmdbToggleAction = nullptr;
    QLineEdit* m_omdbKeyEdit = nullptr;
    QAction* m_omdbToggleAction = nullptr;
    QPushButton* m_clearCacheButton = nullptr;
    QLabel* m_cacheFeedbackLabel = nullptr;

    // Tab 3: Network & Proxy
    QCheckBox* m_proxyEnabledCheck = nullptr;
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyHostEdit = nullptr;
    QSpinBox* m_proxyPortSpin = nullptr;
    QLineEdit* m_proxyUserEdit = nullptr;
    QLineEdit* m_proxyPassEdit = nullptr;
    QAction* m_proxyPassToggleAction = nullptr;
    QSpinBox* m_timeoutSecondsSpin = nullptr;

    // Tab 4: Appearance & General
    QComboBox* m_languageCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QSpinBox* m_maxResultsSpin = nullptr;
    QPushButton* m_resetDisclaimerButton = nullptr;
    QPushButton* m_clearHistoryButton = nullptr;
    QLabel* m_maintenanceFeedbackLabel = nullptr;
};

} // namespace btsearcher

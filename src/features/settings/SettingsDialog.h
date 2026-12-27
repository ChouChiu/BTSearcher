// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/auth/AuthService.h"
#include "features/settings/SettingsService.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <QDialog>
#include <QList>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QWidget;

namespace btsearcher {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(SettingsService& settingsService, AuthService& authService, HttpClient& httpClient,
                            QWidget* parent = nullptr);
    ~SettingsDialog() override = default;

signals:
    void settingsApplied(const AppSettings& settings);
    void clearMetadataCacheRequested();
    void resetDisclaimerRequested();
    void clearHistoryRequested();

private:
    QWidget* buildSitesTab();
    QWidget* buildMetadataTab();
    QWidget* buildNetworkTab();
    QWidget* buildAppearanceTab();

    void loadSettingsToUi(const AppSettings& settings);
    [[nodiscard]] AppSettings collectSettingsFromUi() const;
    void applySettings();

    void populateBuiltInSitesTable(const QList<SiteConfig>& sites);
    void refreshTorznabTable();

    void onAddTorznab();
    void onEditTorznab();
    void onRemoveTorznab();
    void updateProxyFieldsEnabled();

    SettingsService& m_settingsService;
    HttpClient& m_httpClient;

    QList<SiteConfig> m_builtInSites;
    QList<SiteConfig> m_torznabSites;

    QTabWidget* m_tabs = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // Tab 1: Search Sites & Torznab
    QTableWidget* m_sitesTable = nullptr;
    QTableWidget* m_torznabTable = nullptr;
    QPushButton* m_torznabAddButton = nullptr;
    QPushButton* m_torznabEditButton = nullptr;
    QPushButton* m_torznabRemoveButton = nullptr;

    // Tab 2: Metadata APIs
    QLineEdit* m_tmdbKeyEdit = nullptr;
    QLineEdit* m_omdbKeyEdit = nullptr;
    QPushButton* m_clearCacheButton = nullptr;
    QLabel* m_cacheFeedbackLabel = nullptr;

    // Tab 3: Network & Proxy
    QCheckBox* m_proxyEnabledCheck = nullptr;
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyHostEdit = nullptr;
    QSpinBox* m_proxyPortSpin = nullptr;
    QLineEdit* m_proxyUserEdit = nullptr;
    QLineEdit* m_proxyPassEdit = nullptr;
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

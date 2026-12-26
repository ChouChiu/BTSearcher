// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/auth/AuthService.h"
#include "features/settings/SettingsService.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <QDialog>
#include <QList>
#include <QString>

#include <optional>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QEvent;
class QFrame;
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
    explicit SettingsDialog(
        SettingsService& settingsService,
        AuthService& authService,
        HttpClient& httpClient,
        QWidget* parent = nullptr
    );
    ~SettingsDialog() override = default;

signals:
    void settingsApplied(const AppSettings& settings);
    void clearMetadataCacheRequested();
    void resetDisclaimerRequested();
    void clearHistoryRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    QWidget* buildSitesAndAuthTab();
    QWidget* buildMetadataTab();
    QWidget* buildNetworkTab();
    QWidget* buildAppearanceTab();

    void loadSettingsToUi(const AppSettings& settings);
    [[nodiscard]] AppSettings collectSettingsFromUi() const;
    void applySettings();

    void populateBuiltInSitesTable(const QList<SiteConfig>& sites);
    void refreshTorznabTable();
    [[nodiscard]] SiteConfig currentRuTrackerConfig() const;

    void refreshRuTrackerStatus(const QString& overrideMessage = {}, bool isError = false);
    void setRuTrackerAuthBusy(bool busy);

    void onRuTrackerCredentialLogin();
    void handleRuTrackerLoginResponse(
        const SiteConfig& site,
        const QString& username,
        const QString& password,
        std::expected<LoginResult, QString> result
    );
    void onRuTrackerWebLogin();
    void onRuTrackerImportCookie();
    void onRuTrackerTestSession();
    void onRuTrackerClearSession();

    void onAddTorznab();
    void onEditTorznab();
    void onRemoveTorznab();
    void updateProxyFieldsEnabled();

    SettingsService& m_settingsService;
    AuthService& m_authService;
    HttpClient& m_httpClient;

    QList<SiteConfig> m_builtInSites;
    QList<SiteConfig> m_torznabSites;
    QString m_rtStatusOverrideMessage;
    bool m_rtStatusIsError = false;

    QTabWidget* m_tabs = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // Tab 1: Sites & Auth
    QTableWidget* m_sitesTable = nullptr;
    QFrame* m_rtStatusFrame = nullptr;
    QLabel* m_rtStatusIconLabel = nullptr;
    QLabel* m_rtStatusLabel = nullptr;
    QLineEdit* m_rtUsernameEdit = nullptr;
    QLineEdit* m_rtPasswordEdit = nullptr;
    QPushButton* m_rtLoginButton = nullptr;
    QPushButton* m_rtWebLoginButton = nullptr;
    QPushButton* m_rtTestButton = nullptr;
    QPushButton* m_rtClearButton = nullptr;
    QLineEdit* m_rtCookieImportEdit = nullptr;
    QPushButton* m_rtCookieImportButton = nullptr;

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

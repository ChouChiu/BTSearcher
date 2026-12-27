// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ProviderRegistry.h"
#include "features/settings/SettingsService.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <ElaDialog.h>

class QEvent;
class QPushButton;
class QTabWidget;

namespace btsearcher {

class GeneralSettingsTab;
class MetadataSettingsTab;
class NetworkSettingsTab;
class SitesSettingsTab;

class SettingsDialog : public ElaDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(SettingsService& settingsService, HttpClient& httpClient,
                            const ProviderRegistry* providerRegistry = nullptr, QWidget* parent = nullptr);
    ~SettingsDialog() override = default;

    void setInitialTabIndex(int index);
    void retranslateUi();

signals:
    void settingsApplied(const AppSettings& settings);
    void clearMetadataCacheRequested();
    void resetDisclaimerRequested();
    void clearHistoryRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void loadSettingsToUi(const AppSettings& settings);
    [[nodiscard]] AppSettings collectSettingsFromUi() const;
    void applySettings();
    void updateTabOrderForCurrentTab();

    SettingsService& m_settingsService;
    QTabWidget* m_tabs = nullptr;
    SitesSettingsTab* m_sitesTab = nullptr;
    MetadataSettingsTab* m_metadataTab = nullptr;
    NetworkSettingsTab* m_networkTab = nullptr;
    GeneralSettingsTab* m_generalTab = nullptr;
    QPushButton* m_applyButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
    QPushButton* m_okButton = nullptr;
};

} // namespace btsearcher

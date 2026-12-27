// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsDialog.h"

#include "features/settings/GeneralSettingsTab.h"
#include "features/settings/MetadataSettingsTab.h"
#include "features/settings/NetworkSettingsTab.h"
#include "features/settings/SitesSettingsTab.h"
#include "shared/ui/FluentUiHelpers.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QVBoxLayout>

#include <ElaPushButton.h>
#include <ElaTheme.h>

namespace btsearcher {

SettingsDialog::SettingsDialog(SettingsService& settingsService, HttpClient& httpClient,
                               const ProviderRegistry* providerRegistry, QWidget* parent)
    : ElaDialog(parent), m_settingsService(settingsService) {
    setWindowTitle(tr("Settings"));
    setAccessibleName(tr("Settings"));
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::MaximizeButtonHint | ElaAppBarType::CloseButtonHint);
    setMinimumSize(800, 580);
    resize(900, 650);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 8, 18, 16);
    rootLayout->setSpacing(12);

    m_tabs = new FluentTabWidget(this);
    m_tabs->setAccessibleName(tr("Settings sections"));

    m_networkTab = new NetworkSettingsTab(m_tabs);
    m_sitesTab =
        new SitesSettingsTab(httpClient, providerRegistry, [this]() { return m_networkTab->timeoutMs(); }, m_tabs);
    m_metadataTab = new MetadataSettingsTab(m_tabs);
    m_generalTab = new GeneralSettingsTab(m_tabs);

    m_tabs->addTab(m_sitesTab, tr("Search Sites"));
    m_tabs->addTab(m_metadataTab, tr("Metadata"));
    m_tabs->addTab(m_networkTab, tr("Network & Proxy"));
    m_tabs->addTab(m_generalTab, tr("Appearance & General"));
    rootLayout->addWidget(m_tabs, 1);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);
    footer->addStretch(1);

    auto* applyBtn = new ElaPushButton(tr("Apply"), this);
    auto* cancelBtn = new ElaPushButton(tr("Cancel"), this);
    auto* okBtn = new ElaPushButton(tr("OK"), this);
    okBtn->setIsAccent(true);
    okBtn->setDefault(true);

    m_applyButton = applyBtn;
    m_cancelButton = cancelBtn;
    m_okButton = okBtn;
    footer->addWidget(m_applyButton);
    footer->addWidget(m_cancelButton);
    footer->addWidget(m_okButton);
    rootLayout->addLayout(footer);

    connect(m_metadataTab, &MetadataSettingsTab::clearCacheRequested, this,
            &SettingsDialog::clearMetadataCacheRequested);
    connect(m_generalTab, &GeneralSettingsTab::resetDisclaimerRequested, this,
            &SettingsDialog::resetDisclaimerRequested);
    connect(m_generalTab, &GeneralSettingsTab::clearHistoryRequested, this, &SettingsDialog::clearHistoryRequested);

    connect(m_applyButton, &QPushButton::clicked, this, &SettingsDialog::applySettings);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_okButton, &QPushButton::clicked, this, [this]() {
        applySettings();
        accept();
    });

    QWidget::setTabOrder(m_tabs, m_applyButton);
    QWidget::setTabOrder(m_applyButton, m_cancelButton);
    QWidget::setTabOrder(m_cancelButton, m_okButton);

    loadSettingsToUi(m_settingsService.current());
}

void SettingsDialog::setInitialTabIndex(int index) {
    if (m_tabs != nullptr && index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
    }
}

void SettingsDialog::loadSettingsToUi(const AppSettings& settings) {
    m_sitesTab->loadSites(settings.sites, settings.torznabSites);
    m_metadataTab->load(settings);
    m_networkTab->load(settings);
    m_generalTab->load(settings);
}

AppSettings SettingsDialog::collectSettingsFromUi() const {
    AppSettings settings = m_settingsService.current();
    settings.sites = m_sitesTab->collectBuiltInSites();
    settings.torznabSites = m_sitesTab->collectTorznabSites();
    m_metadataTab->collectInto(settings);
    m_networkTab->collectInto(settings);
    m_generalTab->collectInto(settings);
    return settings;
}

void SettingsDialog::applySettings() {
    const AppSettings updated = collectSettingsFromUi();
    m_settingsService.save(updated);
    emit settingsApplied(updated);
}

} // namespace btsearcher

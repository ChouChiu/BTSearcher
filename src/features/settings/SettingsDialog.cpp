// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsDialog.h"

#include "features/settings/GeneralSettingsTab.h"
#include "features/settings/MetadataSettingsTab.h"
#include "features/settings/NetworkSettingsTab.h"
#include "features/settings/SitesSettingsTab.h"
#include "shared/ui/FluentUiHelpers.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <ElaPushButton.h>

namespace btsearcher {

SettingsDialog::SettingsDialog(SettingsService& settingsService, HttpClient& httpClient,
                               const ProviderRegistry* providerRegistry, QWidget* parent)
    : ElaDialog(parent), m_settingsService(settingsService) {
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::MaximizeButtonHint | ElaAppBarType::CloseButtonHint);
    setMinimumSize(800, 580);
    resize(900, 650);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 8, 18, 16);
    rootLayout->setSpacing(12);

    m_tabs = new FluentTabWidget(this);

    m_networkTab = new NetworkSettingsTab(m_tabs);
    m_sitesTab =
        new SitesSettingsTab(httpClient, providerRegistry, [this]() { return m_networkTab->timeoutMs(); }, m_tabs);
    m_metadataTab = new MetadataSettingsTab(m_tabs);
    m_generalTab = new GeneralSettingsTab(m_tabs);

    m_tabs->addTab(m_sitesTab, QString());
    m_tabs->addTab(m_metadataTab, QString());
    m_tabs->addTab(m_networkTab, QString());
    m_tabs->addTab(m_generalTab, QString());
    rootLayout->addWidget(m_tabs, 1);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);
    footer->addStretch(1);

    auto* applyBtn = new ElaPushButton(this);
    auto* cancelBtn = new ElaPushButton(this);
    auto* okBtn = new ElaPushButton(this);
    okBtn->setIsAccent(true);
    okBtn->setDefault(true);

    m_applyButton = applyBtn;
    m_cancelButton = cancelBtn;
    m_okButton = okBtn;
    footer->addWidget(m_applyButton);
    footer->addWidget(m_cancelButton);
    footer->addWidget(m_okButton);
    rootLayout->addLayout(footer);

    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) { updateTabOrderForCurrentTab(); });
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

    retranslateUi();
    updateTabOrderForCurrentTab();
    loadSettingsToUi(m_settingsService.current());
}

void SettingsDialog::setInitialTabIndex(int index) {
    if (m_tabs != nullptr && index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
        updateTabOrderForCurrentTab();
    }
}

void SettingsDialog::retranslateUi() {
    setWindowTitle(tr("Settings"));
    setAccessibleName(tr("Settings"));
    m_tabs->setAccessibleName(tr("Settings sections"));

    m_tabs->setTabText(0, tr("Search Sites"));
    m_tabs->setTabText(1, tr("Metadata"));
    m_tabs->setTabText(2, tr("Network & Proxy"));
    m_tabs->setTabText(3, tr("Appearance & General"));

    m_applyButton->setText(tr("Apply"));
    m_applyButton->setAccessibleName(tr("Apply settings"));
    m_cancelButton->setText(tr("Cancel"));
    m_cancelButton->setAccessibleName(tr("Cancel"));
    m_okButton->setText(tr("OK"));
    m_okButton->setAccessibleName(tr("Save settings and close"));

    m_sitesTab->retranslateUi();
    m_metadataTab->retranslateUi();
    m_networkTab->retranslateUi();
    m_generalTab->retranslateUi();
}

void SettingsDialog::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ElaDialog::changeEvent(event);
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

void SettingsDialog::updateTabOrderForCurrentTab() {
    QWidget* first = nullptr;
    QWidget* last = nullptr;
    QWidget* page = m_tabs->currentWidget();
    if (page == m_sitesTab) {
        first = m_sitesTab->firstFocusWidget();
        last = m_sitesTab->lastFocusWidget();
    } else if (page == m_metadataTab) {
        first = m_metadataTab->firstFocusWidget();
        last = m_metadataTab->lastFocusWidget();
    } else if (page == m_networkTab) {
        first = m_networkTab->firstFocusWidget();
        last = m_networkTab->lastFocusWidget();
    } else if (page == m_generalTab) {
        first = m_generalTab->firstFocusWidget();
        last = m_generalTab->lastFocusWidget();
    }

    QWidget* tabBar = m_tabs->tabBar();
    if (tabBar != nullptr && first != nullptr && last != nullptr) {
        QWidget::setTabOrder(tabBar, first);
        QWidget::setTabOrder(last, m_applyButton);
    } else if (tabBar != nullptr) {
        QWidget::setTabOrder(tabBar, m_applyButton);
    }
    QWidget::setTabOrder(m_applyButton, m_cancelButton);
    QWidget::setTabOrder(m_cancelButton, m_okButton);
}

} // namespace btsearcher

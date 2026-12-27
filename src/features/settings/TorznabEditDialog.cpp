// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/TorznabEditDialog.h"

#include "features/settings/SitesTableDelegate.h"
#include "shared/ui/FluentDialogs.h"
#include "shared/ui/FluentUiHelpers.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <ElaCheckBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>

#include <utility>

namespace btsearcher {

TorznabEditDialog::TorznabEditDialog(SiteConfig initialSite, QString title, QWidget* parent)
    : ElaDialog(parent), m_site(std::move(initialSite)), m_title(std::move(title)) {
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    setWindowTitle(m_title);
    setAccessibleName(m_title);
    setMinimumWidth(460);
    resize(490, 300);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 12, 18, 16);
    root->setSpacing(12);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* nameEdit = new ElaLineEdit(this);
    nameEdit->setIsClearButtonEnable(false);
    nameEdit->setText(m_site.displayName);
    nameEdit->setPlaceholderText(QApplication::translate("btsearcher::SitesSettingsTab", "e.g. Jackett - All"));
    nameEdit->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Torznab name"));
    m_nameEdit = nameEdit;
    form->addRow(QApplication::translate("btsearcher::SitesSettingsTab", "Name:"), m_nameEdit);

    auto* urlEdit = new ElaLineEdit(this);
    urlEdit->setIsClearButtonEnable(false);
    urlEdit->setText(m_site.baseUrl);
    urlEdit->setPlaceholderText(QStringLiteral("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab"));
    urlEdit->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Torznab endpoint URL"));
    m_urlEdit = urlEdit;
    form->addRow(QApplication::translate("btsearcher::SitesSettingsTab", "Endpoint URL:"), m_urlEdit);

    auto* keyEdit = new ElaLineEdit(this);
    keyEdit->setIsClearButtonEnable(false);
    keyEdit->setEchoMode(QLineEdit::Password);
    keyEdit->setText(m_site.apiKey);
    keyEdit->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Torznab API key"));
    attachPasswordRevealAction(keyEdit, 14);
    m_keyEdit = keyEdit;
    form->addRow(QApplication::translate("btsearcher::SitesSettingsTab", "API Key:"), m_keyEdit);

    m_proxyCombo = createProxyModeCombo(this, proxyModeForSite(m_site));
    m_proxyCombo->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Torznab proxy mode"));
    form->addRow(QApplication::translate("btsearcher::SitesSettingsTab", "Proxy:"), m_proxyCombo);

    auto* enabledCheck = new ElaCheckBox(QApplication::translate("btsearcher::SitesSettingsTab", "Enabled"), this);
    enabledCheck->setChecked(m_site.enabled);
    enabledCheck->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Enable Torznab endpoint"));
    m_enabledCheck = enabledCheck;
    form->addRow(QString(), m_enabledCheck);

    root->addLayout(form);
    root->addStretch(1);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);

    auto* cancelBtn = new ElaPushButton(QApplication::translate("btsearcher::SitesSettingsTab", "Cancel"), this);
    cancelBtn->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Cancel"));
    m_cancelButton = cancelBtn;

    auto* okBtn = new ElaPushButton(QApplication::translate("btsearcher::SitesSettingsTab", "Save"), this);
    okBtn->setAccessibleName(QApplication::translate("btsearcher::SitesSettingsTab", "Save"));
    okBtn->setIsAccent(true);
    okBtn->setDefault(true);
    m_saveButton = okBtn;

    buttons->addWidget(m_cancelButton);
    buttons->addWidget(m_saveButton);
    root->addLayout(buttons);

    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_saveButton, &QPushButton::clicked, this, &TorznabEditDialog::onSaveClicked);

    QWidget::setTabOrder(m_nameEdit, m_urlEdit);
    QWidget::setTabOrder(m_urlEdit, m_keyEdit);
    QWidget::setTabOrder(m_keyEdit, m_proxyCombo);
    QWidget::setTabOrder(m_proxyCombo, m_enabledCheck);
    QWidget::setTabOrder(m_enabledCheck, m_cancelButton);
    QWidget::setTabOrder(m_cancelButton, m_saveButton);
    m_nameEdit->setFocus();
}

SiteConfig TorznabEditDialog::editedSite() const {
    return m_site;
}

bool TorznabEditDialog::edit(QWidget* parent, SiteConfig& site, const QString& title) {
    TorznabEditDialog dialog(site, title, parent);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    site = dialog.editedSite();
    return true;
}

void TorznabEditDialog::onSaveClicked() {
    const QString name = m_nameEdit->text().trimmed();
    const QString rawUrl = m_urlEdit->text().trimmed();
    const QUrl parsed(rawUrl);
    if (name.isEmpty() || !parsed.isValid() ||
        (parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https"))) {
        const QString msg =
            QApplication::translate("btsearcher::SitesSettingsTab", "Enter a name and valid HTTP(S) endpoint URL.");
        showWarningToast(this, m_title, msg);
        announceAccessibility(this, msg);
        return;
    }

    m_site.displayName = name;
    m_site.baseUrl = rawUrl;
    m_site.defaultBaseUrl = rawUrl;
    m_site.apiKey = m_keyEdit->text().trimmed();
    m_site.enabled = m_enabledCheck->isChecked();
    m_site.isTorznab = true;
    applyProxyModeToSite(m_site, m_proxyCombo->currentData().toInt());
    if (m_site.id.trimmed().isEmpty()) {
        m_site.id = QStringLiteral("torznab_") + QUuid::createUuid().toString(QUuid::Id128).left(12);
    }
    accept();
}

} // namespace btsearcher

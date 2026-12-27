// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/NetworkSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaSpinBox.h>
#include <ElaText.h>

#include <algorithm>

namespace btsearcher {

NetworkSettingsTab::NetworkSettingsTab(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 14, 4, 4);
    root->setSpacing(12);

    auto* proxyCard = new FluentCardFrame(this, 8, false);
    auto* proxyCardLayout = new QVBoxLayout(proxyCard);
    proxyCardLayout->setContentsMargins(16, 14, 16, 16);
    proxyCardLayout->setSpacing(10);

    auto* proxyTitle = new ElaText(tr("Global Proxy"), 14, proxyCard);
    proxyTitle->setIsBold(true);
    proxyTitle->setWordWrap(false);
    proxyCardLayout->addWidget(proxyTitle);

    auto* proxyCheck = new ElaCheckBox(tr("Use custom global proxy"), proxyCard);
    proxyCheck->setAccessibleName(tr("Use custom global proxy"));
    m_proxyEnabledCheck = proxyCheck;
    proxyCardLayout->addWidget(m_proxyEnabledCheck);

    auto* proxyHint = new QLabel(
        tr("When disabled, BTSearcher automatically follows your system/desktop proxy settings."), proxyCard);
    proxyHint->setWordWrap(true);
    proxyHint->setForegroundRole(QPalette::PlaceholderText);
    proxyCardLayout->addWidget(proxyHint);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* typeCombo = new ElaComboBox(proxyCard);
    typeCombo->addItem(QStringLiteral("HTTP"), static_cast<int>(ProxyType::Http));
    typeCombo->addItem(QStringLiteral("SOCKS5"), static_cast<int>(ProxyType::Socks5));
    typeCombo->setMinimumWidth(140);
    typeCombo->setAccessibleName(tr("Proxy protocol"));
    m_proxyTypeCombo = typeCombo;
    form->addRow(tr("Protocol:"), m_proxyTypeCombo);

    auto* hostEdit = new ElaLineEdit(proxyCard);
    hostEdit->setIsClearButtonEnable(false);
    hostEdit->setPlaceholderText(QStringLiteral("127.0.0.1"));
    hostEdit->setAccessibleName(tr("Proxy host"));
    m_proxyHostEdit = hostEdit;
    form->addRow(tr("Host:"), m_proxyHostEdit);

    auto* portSpin = new ElaSpinBox(proxyCard);
    portSpin->setRange(0, 65535);
    portSpin->setMinimumWidth(140);
    portSpin->setAccessibleName(tr("Proxy port"));
    m_proxyPortSpin = portSpin;
    form->addRow(tr("Port:"), m_proxyPortSpin);

    auto* userEdit = new ElaLineEdit(proxyCard);
    userEdit->setIsClearButtonEnable(false);
    userEdit->setAccessibleName(tr("Proxy username"));
    m_proxyUserEdit = userEdit;
    form->addRow(tr("Username:"), m_proxyUserEdit);

    auto* passEdit = new ElaLineEdit(proxyCard);
    passEdit->setIsClearButtonEnable(false);
    passEdit->setEchoMode(QLineEdit::Password);
    passEdit->setAccessibleName(tr("Proxy password"));
    attachPasswordRevealAction(passEdit, 14);
    m_proxyPassEdit = passEdit;
    form->addRow(tr("Password:"), m_proxyPassEdit);

    proxyCardLayout->addLayout(form);
    root->addWidget(proxyCard);

    auto* timeoutCard = new FluentCardFrame(this, 8, false);
    auto* timeoutCardLayout = new QVBoxLayout(timeoutCard);
    timeoutCardLayout->setContentsMargins(16, 14, 16, 14);
    timeoutCardLayout->setSpacing(10);

    auto* timeoutTitle = new ElaText(tr("Connection"), 14, timeoutCard);
    timeoutTitle->setIsBold(true);
    timeoutTitle->setWordWrap(false);
    timeoutCardLayout->addWidget(timeoutTitle);

    auto* timeoutForm = new QFormLayout();
    timeoutForm->setHorizontalSpacing(14);
    timeoutForm->setVerticalSpacing(8);

    auto* timeoutSpin = new ElaSpinBox(timeoutCard);
    timeoutSpin->setRange(3, 120);
    timeoutSpin->setSuffix(tr(" s"));
    timeoutSpin->setMinimumWidth(140);
    timeoutSpin->setAccessibleName(tr("Request timeout in seconds"));
    m_timeoutSecondsSpin = timeoutSpin;
    timeoutForm->addRow(tr("Request Timeout:"), m_timeoutSecondsSpin);
    timeoutCardLayout->addLayout(timeoutForm);
    root->addWidget(timeoutCard);

    root->addStretch(1);

    connect(m_proxyEnabledCheck, &QCheckBox::toggled, this, &NetworkSettingsTab::updateProxyFieldsEnabled);

    QWidget::setTabOrder(m_proxyEnabledCheck, m_proxyTypeCombo);
    QWidget::setTabOrder(m_proxyTypeCombo, m_proxyHostEdit);
    QWidget::setTabOrder(m_proxyHostEdit, m_proxyPortSpin);
    QWidget::setTabOrder(m_proxyPortSpin, m_proxyUserEdit);
    QWidget::setTabOrder(m_proxyUserEdit, m_proxyPassEdit);
    QWidget::setTabOrder(m_proxyPassEdit, m_timeoutSecondsSpin);
}

void NetworkSettingsTab::load(const AppSettings& settings) {
    m_proxyEnabledCheck->setChecked(settings.proxy.enabled);
    const int idx = m_proxyTypeCombo->findData(static_cast<int>(settings.proxy.type));
    m_proxyTypeCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    m_proxyHostEdit->setText(settings.proxy.host);
    m_proxyPortSpin->setValue(settings.proxy.port);
    m_proxyUserEdit->setText(settings.proxy.username);
    m_proxyPassEdit->setText(settings.proxy.password);
    m_timeoutSecondsSpin->setValue(std::clamp(settings.requestTimeoutMs / 1000, 3, 120));
    updateProxyFieldsEnabled();
}

void NetworkSettingsTab::collectInto(AppSettings& settings) const {
    settings.proxy.enabled = m_proxyEnabledCheck->isChecked();
    settings.proxy.type = static_cast<ProxyType>(m_proxyTypeCombo->currentData().toInt());
    settings.proxy.host = m_proxyHostEdit->text().trimmed();
    settings.proxy.port = m_proxyPortSpin->value();
    settings.proxy.username = m_proxyUserEdit->text();
    settings.proxy.password = m_proxyPassEdit->text();
    settings.requestTimeoutMs = m_timeoutSecondsSpin->value() * 1000;
}

int NetworkSettingsTab::timeoutMs() const {
    return m_timeoutSecondsSpin->value() * 1000;
}

void NetworkSettingsTab::updateProxyFieldsEnabled() {
    const bool enabled = m_proxyEnabledCheck->isChecked();
    m_proxyTypeCombo->setEnabled(enabled);
    m_proxyHostEdit->setEnabled(enabled);
    m_proxyPortSpin->setEnabled(enabled);
    m_proxyUserEdit->setEnabled(enabled);
    m_proxyPassEdit->setEnabled(enabled);
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/NetworkSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QEvent>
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

    auto* proxyTitle = new ElaText(proxyCard);
    proxyTitle->setTextPixelSize(14);
    proxyTitle->setIsBold(true);
    proxyTitle->setWordWrap(false);
    m_proxyTitle = proxyTitle;
    proxyCardLayout->addWidget(m_proxyTitle);

    auto* proxyCheck = new ElaCheckBox(proxyCard);
    m_proxyEnabledCheck = proxyCheck;
    proxyCardLayout->addWidget(m_proxyEnabledCheck);

    m_proxyHint = new QLabel(proxyCard);
    m_proxyHint->setWordWrap(true);
    m_proxyHint->setForegroundRole(QPalette::PlaceholderText);
    proxyCardLayout->addWidget(m_proxyHint);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* typeCombo = new ElaComboBox(proxyCard);
    typeCombo->addItem(QStringLiteral("HTTP"), static_cast<int>(ProxyType::Http));
    typeCombo->addItem(QStringLiteral("SOCKS5"), static_cast<int>(ProxyType::Socks5));
    typeCombo->setMinimumWidth(140);
    m_proxyTypeCombo = typeCombo;
    m_protocolLabel = new QLabel(proxyCard);
    form->addRow(m_protocolLabel, m_proxyTypeCombo);

    auto* hostEdit = new ElaLineEdit(proxyCard);
    hostEdit->setIsClearButtonEnable(false);
    hostEdit->setPlaceholderText(QStringLiteral("127.0.0.1"));
    m_proxyHostEdit = hostEdit;
    m_hostLabel = new QLabel(proxyCard);
    form->addRow(m_hostLabel, m_proxyHostEdit);

    auto* portSpin = new ElaSpinBox(proxyCard);
    portSpin->setRange(0, 65535);
    portSpin->setMinimumWidth(140);
    m_proxyPortSpin = portSpin;
    m_portLabel = new QLabel(proxyCard);
    form->addRow(m_portLabel, m_proxyPortSpin);

    auto* userEdit = new ElaLineEdit(proxyCard);
    userEdit->setIsClearButtonEnable(false);
    m_proxyUserEdit = userEdit;
    m_userLabel = new QLabel(proxyCard);
    form->addRow(m_userLabel, m_proxyUserEdit);

    auto* passEdit = new ElaLineEdit(proxyCard);
    passEdit->setIsClearButtonEnable(false);
    passEdit->setEchoMode(QLineEdit::Password);
    attachPasswordRevealAction(passEdit, 14, tr("Show or hide password"));
    m_proxyPassEdit = passEdit;
    m_passLabel = new QLabel(proxyCard);
    form->addRow(m_passLabel, m_proxyPassEdit);

    proxyCardLayout->addLayout(form);
    root->addWidget(proxyCard);

    auto* timeoutCard = new FluentCardFrame(this, 8, false);
    auto* timeoutCardLayout = new QVBoxLayout(timeoutCard);
    timeoutCardLayout->setContentsMargins(16, 14, 16, 14);
    timeoutCardLayout->setSpacing(10);

    auto* timeoutTitle = new ElaText(timeoutCard);
    timeoutTitle->setTextPixelSize(14);
    timeoutTitle->setIsBold(true);
    timeoutTitle->setWordWrap(false);
    m_timeoutTitle = timeoutTitle;
    timeoutCardLayout->addWidget(m_timeoutTitle);

    auto* timeoutForm = new QFormLayout();
    timeoutForm->setHorizontalSpacing(14);
    timeoutForm->setVerticalSpacing(8);

    auto* timeoutSpin = new ElaSpinBox(timeoutCard);
    timeoutSpin->setRange(3, 120);
    timeoutSpin->setMinimumWidth(140);
    m_timeoutSecondsSpin = timeoutSpin;
    m_timeoutLabel = new QLabel(timeoutCard);
    timeoutForm->addRow(m_timeoutLabel, m_timeoutSecondsSpin);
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

    retranslateUi();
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

void NetworkSettingsTab::retranslateUi() {
    m_proxyTitle->setText(tr("Global Proxy"));
    m_proxyEnabledCheck->setText(tr("Use custom global proxy"));
    m_proxyEnabledCheck->setAccessibleName(tr("Use custom global proxy"));
    m_proxyHint->setText(tr("When disabled, BTSearcher automatically follows your system/desktop proxy settings."));

    m_protocolLabel->setText(tr("Protocol:"));
    m_proxyTypeCombo->setAccessibleName(tr("Proxy protocol"));
    m_hostLabel->setText(tr("Host:"));
    m_proxyHostEdit->setAccessibleName(tr("Proxy host"));
    m_portLabel->setText(tr("Port:"));
    m_proxyPortSpin->setAccessibleName(tr("Proxy port"));
    m_userLabel->setText(tr("Username:"));
    m_proxyUserEdit->setAccessibleName(tr("Proxy username"));
    m_passLabel->setText(tr("Password:"));
    m_proxyPassEdit->setAccessibleName(tr("Proxy password"));

    m_timeoutTitle->setText(tr("Connection"));
    m_timeoutLabel->setText(tr("Request Timeout:"));
    m_timeoutSecondsSpin->setSuffix(tr(" s"));
    m_timeoutSecondsSpin->setAccessibleName(tr("Request timeout in seconds"));
}

QWidget* NetworkSettingsTab::firstFocusWidget() const noexcept {
    return m_proxyEnabledCheck;
}

QWidget* NetworkSettingsTab::lastFocusWidget() const noexcept {
    return m_timeoutSecondsSpin;
}

void NetworkSettingsTab::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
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

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/GeneralSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QVBoxLayout>

#include <ElaComboBox.h>
#include <ElaPushButton.h>
#include <ElaSpinBox.h>
#include <ElaText.h>

#include <algorithm>

namespace btsearcher {

GeneralSettingsTab::GeneralSettingsTab(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 14, 4, 4);
    root->setSpacing(12);

    auto* uiCard = new FluentCardFrame(this, 8, false);
    auto* uiCardLayout = new QVBoxLayout(uiCard);
    uiCardLayout->setContentsMargins(16, 14, 16, 16);
    uiCardLayout->setSpacing(10);

    auto* uiTitle = new ElaText(tr("Appearance & Search"), 14, uiCard);
    uiTitle->setIsBold(true);
    uiTitle->setWordWrap(false);
    uiCardLayout->addWidget(uiTitle);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);

    auto* langCombo = new ElaComboBox(uiCard);
    langCombo->addItem(QStringLiteral("\u7b80\u4f53\u4e2d\u6587"), QStringLiteral("zh_CN"));
    langCombo->addItem(QStringLiteral("English"), QStringLiteral("en_US"));
    langCombo->setMinimumWidth(180);
    langCombo->setAccessibleName(tr("Interface language"));
    m_languageCombo = langCombo;
    form->addRow(tr("Language:"), m_languageCombo);

    auto* themeCombo = new ElaComboBox(uiCard);
    themeCombo->addItem(tr("System"), QStringLiteral("system"));
    themeCombo->addItem(tr("Light"), QStringLiteral("light"));
    themeCombo->addItem(tr("Dark"), QStringLiteral("dark"));
    themeCombo->setMinimumWidth(180);
    themeCombo->setAccessibleName(tr("Color theme"));
    m_themeCombo = themeCombo;
    form->addRow(tr("Theme:"), m_themeCombo);

    auto* maxResultsSpin = new ElaSpinBox(uiCard);
    maxResultsSpin->setRange(10, 200);
    maxResultsSpin->setSingleStep(10);
    maxResultsSpin->setMinimumWidth(180);
    maxResultsSpin->setAccessibleName(tr("Maximum results per site"));
    m_maxResultsSpin = maxResultsSpin;
    form->addRow(tr("Max Results / Site:"), m_maxResultsSpin);

    uiCardLayout->addLayout(form);
    root->addWidget(uiCard);

    auto* dataCard = new FluentCardFrame(this, 8, false);
    auto* dataCardLayout = new QVBoxLayout(dataCard);
    dataCardLayout->setContentsMargins(16, 14, 16, 14);
    dataCardLayout->setSpacing(10);

    auto* dataTitle = new ElaText(tr("Data & Compliance"), 14, dataCard);
    dataTitle->setIsBold(true);
    dataTitle->setWordWrap(false);
    dataCardLayout->addWidget(dataTitle);

    auto* actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(8);

    auto* clearHistBtn = new ElaPushButton(tr("Clear Search History"), dataCard);
    clearHistBtn->setAccessibleName(tr("Clear search history"));
    m_clearHistoryButton = clearHistBtn;
    actionsRow->addWidget(m_clearHistoryButton);

    auto* resetDiscBtn = new ElaPushButton(tr("Reset Disclaimer"), dataCard);
    resetDiscBtn->setAccessibleName(tr("Reset legal disclaimer acceptance"));
    m_resetDisclaimerButton = resetDiscBtn;
    actionsRow->addWidget(m_resetDisclaimerButton);
    actionsRow->addStretch(1);
    dataCardLayout->addLayout(actionsRow);

    m_feedbackLabel = new QLabel(dataCard);
    m_feedbackLabel->setForegroundRole(QPalette::PlaceholderText);
    dataCardLayout->addWidget(m_feedbackLabel);

    root->addWidget(dataCard);
    root->addStretch(1);

    connect(m_clearHistoryButton, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(this, tr("Clear Search History"), tr("Clear all search history?"),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            emit clearHistoryRequested();
            m_feedbackLabel->setText(tr("Search history cleared."));
        }
    });
    connect(m_resetDisclaimerButton, &QPushButton::clicked, this, [this]() {
        emit resetDisclaimerRequested();
        m_feedbackLabel->setText(tr("Disclaimer will be shown again on next launch."));
    });

    QWidget::setTabOrder(m_languageCombo, m_themeCombo);
    QWidget::setTabOrder(m_themeCombo, m_maxResultsSpin);
    QWidget::setTabOrder(m_maxResultsSpin, m_clearHistoryButton);
    QWidget::setTabOrder(m_clearHistoryButton, m_resetDisclaimerButton);
}

void GeneralSettingsTab::load(const AppSettings& settings) {
    const int langIdx = m_languageCombo->findData(settings.language);
    m_languageCombo->setCurrentIndex(langIdx >= 0 ? langIdx : 0);
    const int themeIdx = m_themeCombo->findData(settings.theme.toLower());
    m_themeCombo->setCurrentIndex(themeIdx >= 0 ? themeIdx : 0);
    m_maxResultsSpin->setValue(std::clamp(settings.maxResultsPerProvider, 10, 200));
    m_feedbackLabel->clear();
}

void GeneralSettingsTab::collectInto(AppSettings& settings) const {
    settings.language = m_languageCombo->currentData().toString();
    settings.theme = m_themeCombo->currentData().toString();
    settings.maxResultsPerProvider = m_maxResultsSpin->value();
}

} // namespace btsearcher

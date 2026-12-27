// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/GeneralSettingsTab.h"

#include "shared/ui/FluentDialogs.h"
#include "shared/ui/FluentUiHelpers.h"

#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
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

    auto* uiTitle = new ElaText(uiCard);
    uiTitle->setTextPixelSize(14);
    uiTitle->setIsBold(true);
    uiTitle->setWordWrap(false);
    m_uiTitle = uiTitle;
    uiCardLayout->addWidget(m_uiTitle);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);

    auto* langCombo = new ElaComboBox(uiCard);
    langCombo->addItem(QStringLiteral("\u7b80\u4f53\u4e2d\u6587"), QStringLiteral("zh_CN"));
    langCombo->addItem(QStringLiteral("English"), QStringLiteral("en_US"));
    langCombo->setMinimumWidth(180);
    m_languageCombo = langCombo;
    m_languageLabel = new QLabel(uiCard);
    form->addRow(m_languageLabel, m_languageCombo);

    auto* themeCombo = new ElaComboBox(uiCard);
    themeCombo->addItem(QString(), QStringLiteral("system"));
    themeCombo->addItem(QString(), QStringLiteral("light"));
    themeCombo->addItem(QString(), QStringLiteral("dark"));
    themeCombo->setMinimumWidth(180);
    m_themeCombo = themeCombo;
    m_themeLabel = new QLabel(uiCard);
    form->addRow(m_themeLabel, m_themeCombo);

    auto* maxResultsSpin = new ElaSpinBox(uiCard);
    maxResultsSpin->setRange(10, 200);
    maxResultsSpin->setSingleStep(10);
    maxResultsSpin->setMinimumWidth(180);
    m_maxResultsSpin = maxResultsSpin;
    m_maxResultsLabel = new QLabel(uiCard);
    form->addRow(m_maxResultsLabel, m_maxResultsSpin);

    uiCardLayout->addLayout(form);
    root->addWidget(uiCard);

    auto* dataCard = new FluentCardFrame(this, 8, false);
    auto* dataCardLayout = new QVBoxLayout(dataCard);
    dataCardLayout->setContentsMargins(16, 14, 16, 14);
    dataCardLayout->setSpacing(10);

    auto* dataTitle = new ElaText(dataCard);
    dataTitle->setTextPixelSize(14);
    dataTitle->setIsBold(true);
    dataTitle->setWordWrap(false);
    m_dataTitle = dataTitle;
    dataCardLayout->addWidget(m_dataTitle);

    auto* actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(8);

    auto* clearHistBtn = new ElaPushButton(dataCard);
    m_clearHistoryButton = clearHistBtn;
    actionsRow->addWidget(m_clearHistoryButton);

    auto* resetDiscBtn = new ElaPushButton(dataCard);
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
        if (confirm(this, tr("Clear Search History"), tr("Clear all search history?"), tr("Clear"), tr("Cancel"),
                    DialogTone::Destructive, false)) {
            emit clearHistoryRequested();
            const QString msg = tr("Search history cleared.");
            m_feedbackLabel->setText(msg);
            announceAccessibility(m_feedbackLabel, msg);
        }
    });
    connect(m_resetDisclaimerButton, &QPushButton::clicked, this, [this]() {
        emit resetDisclaimerRequested();
        const QString msg = tr("Disclaimer will be shown again on next launch.");
        m_feedbackLabel->setText(msg);
        announceAccessibility(m_feedbackLabel, msg);
    });

    QWidget::setTabOrder(m_languageCombo, m_themeCombo);
    QWidget::setTabOrder(m_themeCombo, m_maxResultsSpin);
    QWidget::setTabOrder(m_maxResultsSpin, m_clearHistoryButton);
    QWidget::setTabOrder(m_clearHistoryButton, m_resetDisclaimerButton);

    retranslateUi();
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

void GeneralSettingsTab::retranslateUi() {
    m_uiTitle->setText(tr("Appearance & Search"));
    m_languageLabel->setText(tr("Language:"));
    m_languageCombo->setAccessibleName(tr("Interface language"));

    m_themeLabel->setText(tr("Theme:"));
    m_themeCombo->setAccessibleName(tr("Color theme"));
    if (m_themeCombo->count() >= 3) {
        m_themeCombo->setItemText(0, tr("System"));
        m_themeCombo->setItemText(1, tr("Light"));
        m_themeCombo->setItemText(2, tr("Dark"));
    }

    m_maxResultsLabel->setText(tr("Max Results / Site:"));
    m_maxResultsSpin->setAccessibleName(tr("Maximum results per site"));

    m_dataTitle->setText(tr("Data & Compliance"));
    m_clearHistoryButton->setText(tr("Clear Search History"));
    m_clearHistoryButton->setAccessibleName(tr("Clear search history"));
    m_resetDisclaimerButton->setText(tr("Reset Disclaimer"));
    m_resetDisclaimerButton->setAccessibleName(tr("Reset legal disclaimer acceptance"));
}

QWidget* GeneralSettingsTab::firstFocusWidget() const noexcept {
    return m_languageCombo;
}

QWidget* GeneralSettingsTab::lastFocusWidget() const noexcept {
    return m_resetDisclaimerButton;
}

void GeneralSettingsTab::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

} // namespace btsearcher

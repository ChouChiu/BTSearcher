// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/MetadataSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaText.h>

namespace btsearcher {

MetadataSettingsTab::MetadataSettingsTab(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 14, 4, 4);
    root->setSpacing(12);

    auto* apiCard = new FluentCardFrame(this, 8, false);
    auto* apiCardLayout = new QVBoxLayout(apiCard);
    apiCardLayout->setContentsMargins(16, 14, 16, 16);
    apiCardLayout->setSpacing(10);

    auto* apiTitle = new ElaText(tr("Optional Metadata API Keys"), 14, apiCard);
    apiTitle->setIsBold(true);
    apiTitle->setWordWrap(false);
    apiCardLayout->addWidget(apiTitle);

    auto* apiHint = new QLabel(
        tr("IMDb, Bangumi, AniList, VNDB, Open Library, and Steam IDs resolve automatically without API keys. "
           "Configure TMDb or OMDb keys below for richer movie/TV posters and ratings."),
        apiCard);
    apiHint->setWordWrap(true);
    apiHint->setForegroundRole(QPalette::PlaceholderText);
    apiCardLayout->addWidget(apiHint);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* tmdbEdit = new ElaLineEdit(apiCard);
    tmdbEdit->setIsClearButtonEnable(false);
    tmdbEdit->setEchoMode(QLineEdit::Password);
    tmdbEdit->setPlaceholderText(tr("Optional TMDb v3 API key"));
    tmdbEdit->setAccessibleName(tr("TMDb API key"));
    attachPasswordRevealAction(tmdbEdit, 14);
    m_tmdbKeyEdit = tmdbEdit;
    form->addRow(tr("TMDb API Key:"), m_tmdbKeyEdit);

    auto* omdbEdit = new ElaLineEdit(apiCard);
    omdbEdit->setIsClearButtonEnable(false);
    omdbEdit->setEchoMode(QLineEdit::Password);
    omdbEdit->setPlaceholderText(tr("Optional OMDb API key"));
    omdbEdit->setAccessibleName(tr("OMDb API key"));
    attachPasswordRevealAction(omdbEdit, 14);
    m_omdbKeyEdit = omdbEdit;
    form->addRow(tr("OMDb API Key:"), m_omdbKeyEdit);

    apiCardLayout->addLayout(form);
    root->addWidget(apiCard);

    auto* cacheCard = new FluentCardFrame(this, 8, false);
    auto* cacheCardLayout = new QVBoxLayout(cacheCard);
    cacheCardLayout->setContentsMargins(16, 14, 16, 14);
    cacheCardLayout->setSpacing(8);

    auto* cacheTitle = new ElaText(tr("Local Cache"), 14, cacheCard);
    cacheTitle->setIsBold(true);
    cacheTitle->setWordWrap(false);
    cacheCardLayout->addWidget(cacheTitle);

    auto* cacheRow = new QHBoxLayout();
    cacheRow->setSpacing(10);
    auto* clearBtn = new ElaPushButton(tr("Clear Metadata Cache"), cacheCard);
    clearBtn->setAccessibleName(tr("Clear metadata cache"));
    m_clearCacheButton = clearBtn;
    cacheRow->addWidget(m_clearCacheButton);

    m_feedbackLabel = new QLabel(cacheCard);
    m_feedbackLabel->setForegroundRole(QPalette::PlaceholderText);
    cacheRow->addWidget(m_feedbackLabel, 1);
    cacheCardLayout->addLayout(cacheRow);
    root->addWidget(cacheCard);

    root->addStretch(1);

    connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
        emit clearCacheRequested();
        m_feedbackLabel->setText(tr("Cache cleared."));
    });

    QWidget::setTabOrder(m_tmdbKeyEdit, m_omdbKeyEdit);
    QWidget::setTabOrder(m_omdbKeyEdit, m_clearCacheButton);
}

void MetadataSettingsTab::load(const AppSettings& settings) {
    m_tmdbKeyEdit->setText(settings.tmdbApiKey);
    m_omdbKeyEdit->setText(settings.omdbApiKey);
    m_feedbackLabel->clear();
}

void MetadataSettingsTab::collectInto(AppSettings& settings) const {
    settings.tmdbApiKey = m_tmdbKeyEdit->text().trimmed();
    settings.omdbApiKey = m_omdbKeyEdit->text().trimmed();
}

} // namespace btsearcher

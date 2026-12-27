// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/MetadataSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QEvent>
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

    auto* apiTitle = new ElaText(apiCard);
    apiTitle->setTextPixelSize(14);
    apiTitle->setIsBold(true);
    apiTitle->setWordWrap(false);
    m_apiTitle = apiTitle;
    apiCardLayout->addWidget(m_apiTitle);

    m_apiHint = new QLabel(apiCard);
    m_apiHint->setWordWrap(true);
    m_apiHint->setForegroundRole(QPalette::PlaceholderText);
    apiCardLayout->addWidget(m_apiHint);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* tmdbEdit = new ElaLineEdit(apiCard);
    tmdbEdit->setIsClearButtonEnable(false);
    tmdbEdit->setEchoMode(QLineEdit::Password);
    attachPasswordRevealAction(tmdbEdit, 14);
    m_tmdbKeyEdit = tmdbEdit;
    m_tmdbLabel = new QLabel(apiCard);
    form->addRow(m_tmdbLabel, m_tmdbKeyEdit);

    auto* omdbEdit = new ElaLineEdit(apiCard);
    omdbEdit->setIsClearButtonEnable(false);
    omdbEdit->setEchoMode(QLineEdit::Password);
    attachPasswordRevealAction(omdbEdit, 14);
    m_omdbKeyEdit = omdbEdit;
    m_omdbLabel = new QLabel(apiCard);
    form->addRow(m_omdbLabel, m_omdbKeyEdit);

    apiCardLayout->addLayout(form);
    root->addWidget(apiCard);

    auto* cacheCard = new FluentCardFrame(this, 8, false);
    auto* cacheCardLayout = new QVBoxLayout(cacheCard);
    cacheCardLayout->setContentsMargins(16, 14, 16, 14);
    cacheCardLayout->setSpacing(8);

    auto* cacheTitle = new ElaText(cacheCard);
    cacheTitle->setTextPixelSize(14);
    cacheTitle->setIsBold(true);
    cacheTitle->setWordWrap(false);
    m_cacheTitle = cacheTitle;
    cacheCardLayout->addWidget(m_cacheTitle);

    auto* cacheRow = new QHBoxLayout();
    cacheRow->setSpacing(10);
    auto* clearBtn = new ElaPushButton(cacheCard);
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
        const QString msg = tr("Cache cleared.");
        m_feedbackLabel->setText(msg);
        announceAccessibility(m_feedbackLabel, msg);
    });

    QWidget::setTabOrder(m_tmdbKeyEdit, m_omdbKeyEdit);
    QWidget::setTabOrder(m_omdbKeyEdit, m_clearCacheButton);

    retranslateUi();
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

void MetadataSettingsTab::retranslateUi() {
    m_apiTitle->setText(tr("Optional Metadata API Keys"));
    m_apiHint->setText(
        tr("IMDb, TMDb, Douban, Bangumi, AniList, VNDB, TVMaze, ISBN, Steam, Deezer, and Apple Music resolve without "
           "API keys. Add optional TMDb or OMDb keys below for richer movie/TV posters and ratings."));
    m_tmdbLabel->setText(tr("TMDb API Key:"));
    m_tmdbKeyEdit->setPlaceholderText(tr("Optional TMDb v3 API key"));
    m_tmdbKeyEdit->setAccessibleName(tr("TMDb API key"));
    m_omdbLabel->setText(tr("OMDb API Key:"));
    m_omdbKeyEdit->setPlaceholderText(tr("Optional OMDb API key"));
    m_omdbKeyEdit->setAccessibleName(tr("OMDb API key"));

    m_cacheTitle->setText(tr("Local Cache"));
    m_clearCacheButton->setText(tr("Clear Metadata Cache"));
    m_clearCacheButton->setAccessibleName(tr("Clear metadata cache"));
}

QWidget* MetadataSettingsTab::firstFocusWidget() const noexcept {
    return m_tmdbKeyEdit;
}

QWidget* MetadataSettingsTab::lastFocusWidget() const noexcept {
    return m_clearCacheButton;
}

void MetadataSettingsTab::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

} // namespace btsearcher

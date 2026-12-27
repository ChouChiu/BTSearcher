// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/FilterSortBarWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>

#include <cmath>

namespace btsearcher {
namespace {

constexpr double kBytesPerGiB = 1024.0 * 1024.0 * 1024.0;

QColor mutedWindowTextColor(const QPalette& pal) {
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor bg = pal.color(QPalette::Window);
    constexpr double kWeight = 0.60;
    return QColor::fromRgbF(static_cast<float>(fg.redF() * kWeight + bg.redF() * (1.0 - kWeight)),
                            static_cast<float>(fg.greenF() * kWeight + bg.greenF() * (1.0 - kWeight)),
                            static_cast<float>(fg.blueF() * kWeight + bg.blueF() * (1.0 - kWeight)));
}

void applyMutedPalette(QLabel* label, const QColor& color) {
    if (label == nullptr) {
        return;
    }
    QPalette p = QApplication::palette();
    p.setColor(QPalette::WindowText, color);
    label->setPalette(p);
}

QString sortFieldDisplayName(TorrentProxyModel::SortField field) {
    using SortField = TorrentProxyModel::SortField;
    switch (field) {
    case SortField::Relevance:
        return FilterSortBarWidget::tr("Relevance");
    case SortField::Title:
        return FilterSortBarWidget::tr("Title");
    case SortField::Site:
        return FilterSortBarWidget::tr("Site");
    case SortField::Version:
        return FilterSortBarWidget::tr("Version");
    case SortField::Size:
        return FilterSortBarWidget::tr("Size");
    case SortField::Seeders:
        return FilterSortBarWidget::tr("Seeders");
    case SortField::UploadTime:
        return FilterSortBarWidget::tr("Upload Time");
    case SortField::Rating:
        return FilterSortBarWidget::tr("Rating");
    case SortField::VideoQuality:
        return FilterSortBarWidget::tr("Video Quality");
    case SortField::AudioQuality:
        return FilterSortBarWidget::tr("Audio Quality");
    }
    return FilterSortBarWidget::tr("Relevance");
}

} // namespace

FilterSortBarWidget::FilterSortBarWidget(QWidget* parent) : QWidget(parent) {
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    m_cardFrame = new QFrame(this);
    m_cardFrame->setObjectName(QStringLiteral("filterSortBar"));
    m_cardFrame->setFrameShape(QFrame::NoFrame);
    auto* cardLayout = new QVBoxLayout(m_cardFrame);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(4);

    // Primary single slim strip: quick filter + primary sort + Filters toggle + conditional Reset
    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(6);

    // Kept first in child order so findChild<QLineEdit*>() always resolves to the keyword filter.
    m_keywordEdit = new QLineEdit(m_cardFrame);
    m_keywordEdit->setObjectName(QStringLiteral("quickFilterInput"));
    m_keywordEdit->setClearButtonEnabled(true);
    m_keywordEdit->setMinimumWidth(160);
    m_keywordEdit->setAccessibleName(tr("Filter keyword"));
    topRow->addWidget(m_keywordEdit, 1);

    m_primarySortCombo = new QComboBox(m_cardFrame);
    m_primarySortCombo->setMinimumWidth(115);
    m_primarySortCombo->setAccessibleName(tr("Primary sort field"));
    topRow->addWidget(m_primarySortCombo);

    m_primaryOrderButton = new QToolButton(m_cardFrame);
    m_primaryOrderButton->setAutoRaise(true);
    m_primaryOrderButton->setAccessibleName(tr("Toggle primary sort order"));
    topRow->addWidget(m_primaryOrderButton);

    m_toggleFiltersButton = new QToolButton(m_cardFrame);
    m_toggleFiltersButton->setCheckable(true);
    m_toggleFiltersButton->setChecked(false);
    m_toggleFiltersButton->setAutoRaise(true);
    m_toggleFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggleFiltersButton->setAccessibleName(tr("Toggle advanced filters"));
    topRow->addWidget(m_toggleFiltersButton);

    m_resetButton = new QToolButton(m_cardFrame);
    m_resetButton->setAutoRaise(true);
    m_resetButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_resetButton->setVisible(false);
    m_resetButton->setAccessibleName(tr("Reset filters"));
    topRow->addWidget(m_resetButton);

    cardLayout->addLayout(topRow);

    // Collapsible advanced filter & secondary-sort drawer (hidden by default)
    m_filterContainer = new QWidget(m_cardFrame);
    m_filterContainer->setVisible(false);
    auto* filterVBox = new QVBoxLayout(m_filterContainer);
    filterVBox->setContentsMargins(0, 2, 0, 2);
    filterVBox->setSpacing(6);

    auto* filterRow1 = new QHBoxLayout();
    filterRow1->setContentsMargins(0, 0, 0, 0);
    filterRow1->setSpacing(6);

    m_siteCombo = new QComboBox(m_filterContainer);
    m_siteCombo->setMinimumWidth(120);
    m_siteCombo->setAccessibleName(tr("Filter by site"));
    filterRow1->addWidget(m_siteCombo);

    m_minSeedersSpin = new QSpinBox(m_filterContainer);
    m_minSeedersSpin->setRange(0, 999999);
    m_minSeedersSpin->setSingleStep(5);
    m_minSeedersSpin->setMinimumWidth(118);
    m_minSeedersSpin->setAccessibleName(tr("Minimum seeders"));
    filterRow1->addWidget(m_minSeedersSpin);

    m_minSizeSpin = new QDoubleSpinBox(m_filterContainer);
    m_minSizeSpin->setRange(0.0, 10000.0);
    m_minSizeSpin->setDecimals(2);
    m_minSizeSpin->setSingleStep(0.5);
    m_minSizeSpin->setSuffix(QStringLiteral(" GB"));
    m_minSizeSpin->setMinimumWidth(98);
    m_minSizeSpin->setAccessibleName(tr("Minimum file size in GB"));
    filterRow1->addWidget(m_minSizeSpin);

    m_sizeRangeDashLabel = new QLabel(QStringLiteral("\u2013"), m_filterContainer);
    filterRow1->addWidget(m_sizeRangeDashLabel);

    m_maxSizeSpin = new QDoubleSpinBox(m_filterContainer);
    m_maxSizeSpin->setRange(0.0, 10000.0);
    m_maxSizeSpin->setDecimals(2);
    m_maxSizeSpin->setSingleStep(1.0);
    m_maxSizeSpin->setSuffix(QStringLiteral(" GB"));
    m_maxSizeSpin->setMinimumWidth(98);
    m_maxSizeSpin->setAccessibleName(tr("Maximum file size in GB"));
    filterRow1->addWidget(m_maxSizeSpin);

    m_ratedOnlyCheck = new QCheckBox(m_filterContainer);
    m_ratedOnlyCheck->setAccessibleName(tr("Rated results only"));
    filterRow1->addWidget(m_ratedOnlyCheck);

    filterRow1->addStretch(1);
    filterVBox->addLayout(filterRow1);

    auto* filterRow2 = new QHBoxLayout();
    filterRow2->setContentsMargins(0, 0, 0, 0);
    filterRow2->setSpacing(6);

    m_videoQualityCombo = new QComboBox(m_filterContainer);
    m_videoQualityCombo->setMinimumWidth(145);
    m_videoQualityCombo->setAccessibleName(tr("Minimum video quality"));
    filterRow2->addWidget(m_videoQualityCombo);

    m_audioQualityCombo = new QComboBox(m_filterContainer);
    m_audioQualityCombo->setMinimumWidth(140);
    m_audioQualityCombo->setAccessibleName(tr("Minimum audio quality"));
    filterRow2->addWidget(m_audioQualityCombo);

    filterRow2->addSpacing(8);

    m_secondarySortLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_secondarySortLabel);

    m_secondarySortCombo = new QComboBox(m_filterContainer);
    m_secondarySortCombo->setMinimumWidth(115);
    m_secondarySortCombo->setAccessibleName(tr("Secondary sort field"));
    m_secondarySortLabel->setBuddy(m_secondarySortCombo);
    filterRow2->addWidget(m_secondarySortCombo);

    m_secondaryOrderButton = new QToolButton(m_filterContainer);
    m_secondaryOrderButton->setAutoRaise(true);
    m_secondaryOrderButton->setAccessibleName(tr("Toggle secondary sort order"));
    filterRow2->addWidget(m_secondaryOrderButton);

    filterRow2->addStretch(1);
    filterVBox->addLayout(filterRow2);

    cardLayout->addWidget(m_filterContainer);
    outerLayout->addWidget(m_cardFrame);

    // Populate initial combos
    populateSortCombo(m_primarySortCombo, TorrentProxyModel::SortField::Seeders);
    populateSortCombo(m_secondarySortCombo, TorrentProxyModel::SortField::Rating);
    populateQualityCombos();
    setSites({});

    // Connections
    connect(m_toggleFiltersButton, &QToolButton::toggled, this, &FilterSortBarWidget::setExpanded);

    connect(m_primarySortCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitSortChanged(); });
    connect(m_secondarySortCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitSortChanged(); });

    connect(m_primaryOrderButton, &QToolButton::clicked, this, [this]() {
        m_primaryOrder = (m_primaryOrder == Qt::DescendingOrder) ? Qt::AscendingOrder : Qt::DescendingOrder;
        updateOrderButtonText(m_primaryOrderButton, m_primaryOrder);
        emitSortChanged();
    });
    connect(m_secondaryOrderButton, &QToolButton::clicked, this, [this]() {
        m_secondaryOrder = (m_secondaryOrder == Qt::DescendingOrder) ? Qt::AscendingOrder : Qt::DescendingOrder;
        updateOrderButtonText(m_secondaryOrderButton, m_secondaryOrder);
        emitSortChanged();
    });

    connect(m_resetButton, &QToolButton::clicked, this, &FilterSortBarWidget::resetFilters);

    connect(m_keywordEdit, &QLineEdit::textChanged, this, [this](const QString&) { emitFilterChanged(); });
    connect(m_siteCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_minSeedersSpin, &QSpinBox::valueChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_minSizeSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitFilterChanged(); });
    connect(m_maxSizeSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitFilterChanged(); });
    connect(m_videoQualityCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_audioQualityCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_ratedOnlyCheck, &QCheckBox::toggled, this, [this](bool) { emitFilterChanged(); });

    updateThemeStyling();
    retranslateUi();
}

void FilterSortBarWidget::setSites(const QList<SiteConfig>& sites) {
    const QString previousSiteId = m_siteCombo->currentData().toString();
    m_sites = sites;

    const QSignalBlocker blocker(m_siteCombo);
    m_siteCombo->clear();
    m_siteCombo->addItem(tr("All Sites"), QString());
    for (const SiteConfig& site : m_sites) {
        const QString label = !site.displayName.trimmed().isEmpty() ? site.displayName.trimmed() : site.id;
        m_siteCombo->addItem(label, site.id);
    }

    const int restoreIdx = m_siteCombo->findData(previousSiteId);
    m_siteCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
    updateFilterControlsState();
}

void FilterSortBarWidget::syncPrimarySort(TorrentProxyModel::SortField field, Qt::SortOrder order) {
    const QSignalBlocker comboBlocker(m_primarySortCombo);
    const int idx = m_primarySortCombo->findData(static_cast<int>(field));
    if (idx >= 0) {
        m_primarySortCombo->setCurrentIndex(idx);
    }
    m_primaryOrder = order;
    updateOrderButtonText(m_primaryOrderButton, m_primaryOrder);
}

void FilterSortBarWidget::setExpanded(bool expanded) {
    m_expanded = expanded;
    m_filterContainer->setVisible(expanded);
    if (m_toggleFiltersButton->isChecked() != expanded) {
        const QSignalBlocker blocker(m_toggleFiltersButton);
        m_toggleFiltersButton->setChecked(expanded);
    }
    updateFilterControlsState();
}

bool FilterSortBarWidget::isExpanded() const noexcept {
    return m_expanded;
}

void FilterSortBarWidget::focusKeywordFilter() {
    if (m_keywordEdit != nullptr) {
        m_keywordEdit->setFocus();
        m_keywordEdit->selectAll();
    }
}

TorrentProxyModel::FilterCriteria FilterSortBarWidget::currentFilterCriteria() const {
    TorrentProxyModel::FilterCriteria criteria;
    criteria.keyword = m_keywordEdit->text().trimmed();
    criteria.minSeeders = m_minSeedersSpin->value();

    if (m_minSizeSpin->value() > 0.0) {
        criteria.minSizeBytes = static_cast<qint64>(std::llround(m_minSizeSpin->value() * kBytesPerGiB));
    }
    if (m_maxSizeSpin->value() > 0.0) {
        criteria.maxSizeBytes = static_cast<qint64>(std::llround(m_maxSizeSpin->value() * kBytesPerGiB));
    }

    criteria.minVideoQualityScore = m_videoQualityCombo->currentData().toInt();
    criteria.minAudioQualityScore = m_audioQualityCombo->currentData().toInt();

    const QString selectedSite = m_siteCombo->currentData().toString();
    if (!selectedSite.isEmpty()) {
        criteria.allowedProviders.insert(selectedSite);
    }

    criteria.ratedOnly = m_ratedOnlyCheck->isChecked();
    return criteria;
}

void FilterSortBarWidget::resetFilters() {
    {
        const QSignalBlocker b1(m_keywordEdit);
        const QSignalBlocker b2(m_siteCombo);
        const QSignalBlocker b3(m_minSeedersSpin);
        const QSignalBlocker b4(m_minSizeSpin);
        const QSignalBlocker b5(m_maxSizeSpin);
        const QSignalBlocker b6(m_videoQualityCombo);
        const QSignalBlocker b7(m_audioQualityCombo);
        const QSignalBlocker b8(m_ratedOnlyCheck);

        m_keywordEdit->clear();
        m_siteCombo->setCurrentIndex(0);
        m_minSeedersSpin->setValue(0);
        m_minSizeSpin->setValue(0.0);
        m_maxSizeSpin->setValue(0.0);
        m_videoQualityCombo->setCurrentIndex(0);
        m_audioQualityCombo->setCurrentIndex(0);
        m_ratedOnlyCheck->setChecked(false);
    }

    emitFilterChanged();
}

void FilterSortBarWidget::retranslateUi() {
    m_keywordEdit->setPlaceholderText(tr("Filter results..."));
    m_primarySortCombo->setToolTip(tr("Primary sort field"));
    m_secondarySortLabel->setText(tr("Then:"));
    m_secondarySortCombo->setToolTip(tr("Secondary sort field"));
    m_resetButton->setText(tr("Reset"));
    m_resetButton->setToolTip(tr("Reset all active filters"));

    m_siteCombo->setToolTip(tr("Filter by site"));
    m_minSeedersSpin->setSpecialValueText(tr("Any seeders"));
    m_minSeedersSpin->setPrefix(QStringLiteral("\u2265 "));
    m_minSeedersSpin->setSuffix(tr(" seeders"));
    m_minSeedersSpin->setToolTip(tr("Minimum seeders"));

    m_minSizeSpin->setSpecialValueText(tr("Min size"));
    m_minSizeSpin->setToolTip(tr("Minimum file size (GB)"));
    m_maxSizeSpin->setSpecialValueText(tr("Max size"));
    m_maxSizeSpin->setToolTip(tr("Maximum file size (GB)"));

    m_videoQualityCombo->setToolTip(tr("Minimum video quality"));
    m_audioQualityCombo->setToolTip(tr("Minimum audio quality"));
    m_ratedOnlyCheck->setText(tr("Rated only"));

    const auto primaryField = static_cast<TorrentProxyModel::SortField>(m_primarySortCombo->currentData().toInt());
    const auto secondaryField = static_cast<TorrentProxyModel::SortField>(m_secondarySortCombo->currentData().toInt());
    populateSortCombo(m_primarySortCombo, primaryField);
    populateSortCombo(m_secondarySortCombo, secondaryField);
    updateOrderButtonText(m_primaryOrderButton, m_primaryOrder);
    updateOrderButtonText(m_secondaryOrderButton, m_secondaryOrder);

    populateQualityCombos();

    if (m_siteCombo->count() > 0) {
        m_siteCombo->setItemText(0, tr("All Sites"));
    }

    updateFilterControlsState();
}

void FilterSortBarWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateThemeStyling();
            break;
        default:
            break;
        }
    }
    QWidget::changeEvent(event);
}

void FilterSortBarWidget::emitSortChanged() {
    const auto primary = static_cast<TorrentProxyModel::SortField>(m_primarySortCombo->currentData().toInt());
    const auto secondary = static_cast<TorrentProxyModel::SortField>(m_secondarySortCombo->currentData().toInt());
    emit sortChanged(primary, m_primaryOrder, secondary, m_secondaryOrder);
}

void FilterSortBarWidget::emitFilterChanged() {
    updateFilterControlsState();
    emit filterChanged(currentFilterCriteria());
}

int FilterSortBarWidget::activeAdvancedFilterCount() const {
    int count = 0;
    if (!m_siteCombo->currentData().toString().isEmpty()) {
        ++count;
    }
    if (m_minSeedersSpin->value() > 0) {
        ++count;
    }
    if (m_minSizeSpin->value() > 0.0 || m_maxSizeSpin->value() > 0.0) {
        ++count;
    }
    if (m_videoQualityCombo->currentData().toInt() > 0) {
        ++count;
    }
    if (m_audioQualityCombo->currentData().toInt() > 0) {
        ++count;
    }
    if (m_ratedOnlyCheck->isChecked()) {
        ++count;
    }
    return count;
}

void FilterSortBarWidget::updateFilterControlsState() {
    const int advancedCount = activeAdvancedFilterCount();
    const bool hasKeyword = !m_keywordEdit->text().trimmed().isEmpty();
    const bool hasAnyFilter = hasKeyword || (advancedCount > 0);

    if (advancedCount > 0) {
        m_toggleFiltersButton->setText(m_expanded ? tr("Filters (%1) \u25B4").arg(advancedCount)
                                                  : tr("Filters (%1) \u25BE").arg(advancedCount));
    } else {
        m_toggleFiltersButton->setText(m_expanded ? tr("Filters \u25B4") : tr("Filters \u25BE"));
    }

    m_resetButton->setVisible(hasAnyFilter);
}

void FilterSortBarWidget::updateOrderButtonText(QToolButton* button, Qt::SortOrder order) {
    if (order == Qt::AscendingOrder) {
        button->setText(QStringLiteral("\u2191"));
        button->setToolTip(tr("Ascending order (click to toggle)"));
    } else {
        button->setText(QStringLiteral("\u2193"));
        button->setToolTip(tr("Descending order (click to toggle)"));
    }
}

void FilterSortBarWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const QColor muted = mutedWindowTextColor(QApplication::palette());
    applyMutedPalette(m_secondarySortLabel, muted);
    applyMutedPalette(m_sizeRangeDashLabel, muted);

    if (m_toggleFiltersButton != nullptr) {
        m_toggleFiltersButton->setIcon(
            QIcon::fromTheme(QStringLiteral("view-filter"), QIcon(QStringLiteral(":/icons/filter.svg"))));
    }
    if (m_resetButton != nullptr) {
        m_resetButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear")));
    }

    m_updatingTheme = false;
}

void FilterSortBarWidget::populateSortCombo(QComboBox* combo, TorrentProxyModel::SortField selected) {
    using SortField = TorrentProxyModel::SortField;
    static constexpr SortField kOrderedFields[] = {
        SortField::Seeders,      SortField::Size,    SortField::UploadTime, SortField::Rating, SortField::VideoQuality,
        SortField::AudioQuality, SortField::Version, SortField::Site,       SortField::Title,  SortField::Relevance};

    const QSignalBlocker blocker(combo);
    combo->clear();
    for (const SortField field : kOrderedFields) {
        combo->addItem(sortFieldDisplayName(field), static_cast<int>(field));
    }

    const int idx = combo->findData(static_cast<int>(selected));
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void FilterSortBarWidget::populateQualityCombos() {
    const int prevVideo = m_videoQualityCombo->currentData().toInt();
    const int prevAudio = m_audioQualityCombo->currentData().toInt();

    {
        const QSignalBlocker blocker(m_videoQualityCombo);
        m_videoQualityCombo->clear();
        m_videoQualityCombo->addItem(tr("Any video"), 0);
        m_videoQualityCombo->addItem(tr("4K / 2160p+"), 4000);
        m_videoQualityCombo->addItem(tr("REMUX / BluRay (1080p+)"), 2300);
        m_videoQualityCombo->addItem(tr("1080p+"), 2000);
        m_videoQualityCombo->addItem(tr("720p+"), 1000);

        const int idx = m_videoQualityCombo->findData(prevVideo);
        m_videoQualityCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    {
        const QSignalBlocker blocker(m_audioQualityCombo);
        m_audioQualityCombo->clear();
        m_audioQualityCombo->addItem(tr("Any audio"), 0);
        m_audioQualityCombo->addItem(tr("Atmos / Lossless"), 3200);
        m_audioQualityCombo->addItem(tr("Surround 5.1+"), 2100);
        m_audioQualityCombo->addItem(tr("AAC / MP3+"), 800);

        const int idx = m_audioQualityCombo->findData(prevAudio);
        m_audioQualityCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }
}

} // namespace btsearcher

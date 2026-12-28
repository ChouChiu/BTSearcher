// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/FilterSortBarWidget.h"

#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QVariant>

#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaDoubleSpinBox.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaSpinBox.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

#include <algorithm>
#include <cmath>

namespace btsearcher {
namespace {

constexpr double kBytesPerGiB = 1024.0 * 1024.0 * 1024.0;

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
    m_cardLayout = new QVBoxLayout(m_cardFrame);
    m_cardLayout->setContentsMargins(0, 0, 0, 0);
    m_cardLayout->setSpacing(4);

    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(6);

    auto* keywordEdit = new ElaLineEdit(m_cardFrame);
    keywordEdit->setIsClearButtonEnable(false);
    keywordEdit->setMinimumWidth(140);
    keywordEdit->setAccessibleName(tr("Filter keyword"));
    attachLineEditLeadingIcon(keywordEdit, ElaIconType::Filter, 12);
    attachLineEditClearAction(keywordEdit, 12);
    m_keywordEdit = keywordEdit;
    topRow->addWidget(m_keywordEdit, 1);

    auto* primarySortCombo = new ElaComboBox(m_cardFrame);
    primarySortCombo->setMinimumWidth(116);
    primarySortCombo->setAccessibleName(tr("Primary sort field"));
    m_primarySortCombo = primarySortCombo;
    topRow->addWidget(m_primarySortCombo);

    auto* primaryOrderBtn = new ElaToolButton(m_cardFrame);
    primaryOrderBtn->setIsTransparent(true);
    primaryOrderBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    primaryOrderBtn->setAccessibleName(tr("Toggle primary sort order"));
    m_primaryOrderButton = primaryOrderBtn;
    topRow->addWidget(m_primaryOrderButton);

    auto* toggleFiltersBtn = new ElaToolButton(m_cardFrame);
    toggleFiltersBtn->setCheckable(true);
    toggleFiltersBtn->setChecked(false);
    toggleFiltersBtn->setIsTransparent(true);
    toggleFiltersBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggleFiltersBtn->setAccessibleName(tr("Toggle advanced filters"));
    m_toggleFiltersButton = toggleFiltersBtn;
    topRow->addWidget(m_toggleFiltersButton);

    auto* resetBtn = new ElaToolButton(m_cardFrame);
    resetBtn->setIsTransparent(true);
    resetBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    resetBtn->setVisible(false);
    resetBtn->setAccessibleName(tr("Reset filters"));
    m_resetButton = resetBtn;
    topRow->addWidget(m_resetButton);

    m_cardLayout->addLayout(topRow);

    m_filterContainer = new FluentCardFrame(m_cardFrame, 8, false);
    m_filterContainer->setVisible(false);
    auto* filterVBox = new QVBoxLayout(m_filterContainer);
    filterVBox->setContentsMargins(10, 8, 10, 8);
    filterVBox->setSpacing(8);

    auto* filterRow1 = new QHBoxLayout();
    filterRow1->setContentsMargins(0, 0, 0, 0);
    filterRow1->setSpacing(8);

    auto* siteCombo = new ElaComboBox(m_filterContainer);
    siteCombo->setMinimumWidth(128);
    siteCombo->setAccessibleName(tr("Filter by site"));
    m_siteCombo = siteCombo;
    filterRow1->addWidget(m_siteCombo);

    auto configureSpinLineEdit = [](QAbstractSpinBox* spin) {
        if (spin == nullptr) {
            return;
        }
        spin->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        if (auto* le = spin->findChild<QLineEdit*>()) {
            le->setTextMargins(6, 0, 2, 0);
        }
    };

    auto* minSeedersSpin = new ElaSpinBox(m_filterContainer);
    minSeedersSpin->setRange(0, 999999);
    minSeedersSpin->setSingleStep(5);
    minSeedersSpin->setMinimumWidth(152);
    minSeedersSpin->setAccessibleName(tr("Minimum seeders"));
    configureSpinLineEdit(minSeedersSpin);
    m_minSeedersSpin = minSeedersSpin;
    filterRow1->addWidget(m_minSeedersSpin);

    auto* minSizeSpin = new ElaDoubleSpinBox(m_filterContainer);
    minSizeSpin->setRange(0.0, 10000.0);
    minSizeSpin->setDecimals(2);
    minSizeSpin->setSingleStep(0.5);
    minSizeSpin->setSuffix(QStringLiteral(" GB"));
    minSizeSpin->setMinimumWidth(156);
    minSizeSpin->setAccessibleName(tr("Minimum file size in GB"));
    configureSpinLineEdit(minSizeSpin);
    m_minSizeSpin = minSizeSpin;
    filterRow1->addWidget(m_minSizeSpin);

    m_sizeRangeDashLabel = new QLabel(QStringLiteral("\u2013"), m_filterContainer);
    filterRow1->addWidget(m_sizeRangeDashLabel);

    auto* maxSizeSpin = new ElaDoubleSpinBox(m_filterContainer);
    maxSizeSpin->setRange(0.0, 10000.0);
    maxSizeSpin->setDecimals(2);
    maxSizeSpin->setSingleStep(1.0);
    maxSizeSpin->setSuffix(QStringLiteral(" GB"));
    maxSizeSpin->setMinimumWidth(156);
    maxSizeSpin->setAccessibleName(tr("Maximum file size in GB"));
    configureSpinLineEdit(maxSizeSpin);
    m_maxSizeSpin = maxSizeSpin;
    filterRow1->addWidget(m_maxSizeSpin);

    auto* ratedOnlyCheck = new ElaCheckBox(m_filterContainer);
    ratedOnlyCheck->setAccessibleName(tr("Rated results only"));
    m_ratedOnlyCheck = ratedOnlyCheck;
    filterRow1->addWidget(m_ratedOnlyCheck);

    filterRow1->addStretch(1);
    filterVBox->addLayout(filterRow1);

    auto* filterRow2 = new QHBoxLayout();
    filterRow2->setContentsMargins(0, 0, 0, 0);
    filterRow2->setSpacing(8);

    auto* videoQualityCombo = new ElaComboBox(m_filterContainer);
    videoQualityCombo->setMinimumWidth(140);
    videoQualityCombo->setAccessibleName(tr("Minimum video quality"));
    m_videoQualityCombo = videoQualityCombo;
    filterRow2->addWidget(m_videoQualityCombo);

    auto* audioQualityCombo = new ElaComboBox(m_filterContainer);
    audioQualityCombo->setMinimumWidth(132);
    audioQualityCombo->setAccessibleName(tr("Minimum audio quality"));
    m_audioQualityCombo = audioQualityCombo;
    filterRow2->addWidget(m_audioQualityCombo);

    filterRow2->addSpacing(8);

    m_secondarySortLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_secondarySortLabel);

    auto* secondarySortCombo = new ElaComboBox(m_filterContainer);
    secondarySortCombo->setMinimumWidth(116);
    secondarySortCombo->setAccessibleName(tr("Secondary sort field"));
    m_secondarySortLabel->setBuddy(secondarySortCombo);
    m_secondarySortCombo = secondarySortCombo;
    filterRow2->addWidget(m_secondarySortCombo);

    auto* secondaryOrderBtn = new ElaToolButton(m_filterContainer);
    secondaryOrderBtn->setIsTransparent(true);
    secondaryOrderBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    secondaryOrderBtn->setAccessibleName(tr("Toggle secondary sort order"));
    m_secondaryOrderButton = secondaryOrderBtn;
    filterRow2->addWidget(m_secondaryOrderButton);

    filterRow2->addStretch(1);
    filterVBox->addLayout(filterRow2);

    m_cardLayout->addWidget(m_filterContainer);
    outerLayout->addWidget(m_cardFrame);

    setTabOrder(m_keywordEdit, m_primarySortCombo);
    setTabOrder(m_primarySortCombo, m_primaryOrderButton);
    setTabOrder(m_primaryOrderButton, m_toggleFiltersButton);
    setTabOrder(m_toggleFiltersButton, m_resetButton);
    setTabOrder(m_resetButton, m_siteCombo);
    setTabOrder(m_siteCombo, m_minSeedersSpin);
    setTabOrder(m_minSeedersSpin, m_minSizeSpin);
    setTabOrder(m_minSizeSpin, m_maxSizeSpin);
    setTabOrder(m_maxSizeSpin, m_ratedOnlyCheck);
    setTabOrder(m_ratedOnlyCheck, m_videoQualityCombo);
    setTabOrder(m_videoQualityCombo, m_audioQualityCombo);
    setTabOrder(m_audioQualityCombo, m_secondarySortCombo);
    setTabOrder(m_secondarySortCombo, m_secondaryOrderButton);

    populateSortCombo(m_primarySortCombo, TorrentProxyModel::SortField::Seeders);
    populateSortCombo(m_secondarySortCombo, TorrentProxyModel::SortField::Rating);
    populateQualityCombos();
    setSites({});

    connect(m_toggleFiltersButton, &QToolButton::toggled, this, &FilterSortBarWidget::setExpanded);
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { updateThemeStyling(); });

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

    updateControlHeights();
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
        const QString label = localizedSiteDisplayName(site.id, site.displayName);
        m_siteCombo->addItem(label, site.id);
    }

    const int restoreIdx = m_siteCombo->findData(previousSiteId);
    m_siteCombo->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
    updateFilterControlsState();
    updateControlHeights();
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
    updateControlHeights();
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
        for (int i = 0; i < m_sites.size() && (i + 1) < m_siteCombo->count(); ++i) {
            const SiteConfig& site = m_sites.at(i);
            m_siteCombo->setItemText(i + 1, localizedSiteDisplayName(site.id, site.displayName));
        }
    }

    updateFilterControlsState();
    updateControlHeights();
}

QWidget* FilterSortBarWidget::detachFilterPanel(QWidget* newParent) {
    if (m_filterContainer == nullptr) {
        return nullptr;
    }
    if (m_cardLayout != nullptr) {
        m_cardLayout->removeWidget(m_filterContainer);
    }
    m_filterContainer->setParent(newParent);
    m_filterContainer->setVisible(m_expanded);
    return m_filterContainer;
}

QWidget* FilterSortBarWidget::filterPanel() const noexcept {
    return m_filterContainer;
}

QWidget* FilterSortBarWidget::firstFocusWidget() const noexcept {
    return m_keywordEdit;
}

QWidget* FilterSortBarWidget::lastTopRowFocusWidget() const noexcept {
    return m_resetButton;
}

QWidget* FilterSortBarWidget::firstFilterPanelFocusWidget() const noexcept {
    return m_siteCombo;
}

QWidget* FilterSortBarWidget::lastFilterPanelFocusWidget() const noexcept {
    return m_secondaryOrderButton;
}

void FilterSortBarWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::FontChange:
            updateControlHeights();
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

    if (auto* elaToggle = qobject_cast<ElaToolButton*>(m_toggleFiltersButton)) {
        elaToggle->setIsSelected(m_expanded || advancedCount > 0);
    }
    m_resetButton->setVisible(hasAnyFilter);
}

void FilterSortBarWidget::updateOrderButtonText(QToolButton* button, Qt::SortOrder order) {
    if (auto* elaBtn = qobject_cast<ElaToolButton*>(button)) {
        elaBtn->setElaIcon(order == Qt::AscendingOrder ? ElaIconType::ArrowUpShortWide
                                                       : ElaIconType::ArrowDownWideShort);
    }
    if (order == Qt::AscendingOrder) {
        button->setText(QString());
        button->setToolTip(tr("Ascending order (click to toggle)"));
    } else {
        button->setText(QString());
        button->setToolTip(tr("Descending order (click to toggle)"));
    }
}

void FilterSortBarWidget::updateControlHeights() {
    const int btnSize = std::max(32, fontMetrics().height() + 12);
    m_primaryOrderButton->setMinimumSize(btnSize, btnSize);
    m_secondaryOrderButton->setMinimumSize(btnSize, btnSize);

    constexpr int kElaSpinChromeWidth = 104;
    auto fitSpinWidth = [](QAbstractSpinBox* spin, const QString& sampleValue, int floorWidth) {
        if (spin == nullptr) {
            return;
        }
        const QFontMetrics fm(spin->font());
        const int textWidth =
            std::max(fm.horizontalAdvance(spin->specialValueText()), fm.horizontalAdvance(sampleValue));
        spin->setMinimumWidth(std::max(floorWidth, textWidth + kElaSpinChromeWidth));
    };

    fitSpinWidth(m_minSeedersSpin, QStringLiteral("99999"), 152);
    fitSpinWidth(m_minSizeSpin, QStringLiteral("999.99 GB"), 156);
    fitSpinWidth(m_maxSizeSpin, QStringLiteral("999.99 GB"), 156);

    if (m_ratedOnlyCheck != nullptr) {
        const QFontMetrics fm(m_ratedOnlyCheck->font());
        m_ratedOnlyCheck->setMinimumWidth(fm.horizontalAdvance(m_ratedOnlyCheck->text()) + 40);
    }
}

void FilterSortBarWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    const QColor muted = mutedTableTextColor(dark);
    applyMutedPalette(m_secondarySortLabel, muted);
    applyMutedPalette(m_sizeRangeDashLabel, muted);

    if (auto* elaFilterBtn = qobject_cast<ElaToolButton*>(m_toggleFiltersButton)) {
        elaFilterBtn->setElaIcon(ElaIconType::Filter);
    }
    if (auto* elaResetBtn = qobject_cast<ElaToolButton*>(m_resetButton)) {
        elaResetBtn->setElaIcon(ElaIconType::ArrowsRotate);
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

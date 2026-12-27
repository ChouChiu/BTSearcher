// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/FilterSortBarWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>

#include <cmath>

namespace btsearcher {
namespace {

constexpr double kBytesPerGiB = 1024.0 * 1024.0 * 1024.0;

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
    cardLayout->setContentsMargins(0, 2, 0, 2);
    cardLayout->setSpacing(6);

    // Row 1: Sort controls & filter collapse toggle
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    m_toggleFiltersButton = new QToolButton(m_cardFrame);
    m_toggleFiltersButton->setCheckable(true);
    m_toggleFiltersButton->setChecked(true);
    m_toggleFiltersButton->setAutoRaise(true);
    m_toggleFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggleFiltersButton->setIcon(
        QIcon::fromTheme(QStringLiteral("view-filter"), QIcon(QStringLiteral(":/icons/filter.svg"))));
    topRow->addWidget(m_toggleFiltersButton);

    m_primarySortLabel = new QLabel(m_cardFrame);
    topRow->addWidget(m_primarySortLabel);

    m_primarySortCombo = new QComboBox(m_cardFrame);
    m_primarySortCombo->setMinimumWidth(120);
    m_primarySortCombo->setAccessibleName(tr("Primary sort field"));
    m_primarySortLabel->setBuddy(m_primarySortCombo);
    topRow->addWidget(m_primarySortCombo);

    m_primaryOrderButton = new QToolButton(m_cardFrame);
    m_primaryOrderButton->setAutoRaise(true);
    m_primaryOrderButton->setAccessibleName(tr("Toggle primary sort order"));
    topRow->addWidget(m_primaryOrderButton);

    m_secondarySortLabel = new QLabel(m_cardFrame);
    topRow->addWidget(m_secondarySortLabel);

    m_secondarySortCombo = new QComboBox(m_cardFrame);
    m_secondarySortCombo->setMinimumWidth(120);
    m_secondarySortCombo->setAccessibleName(tr("Secondary sort field"));
    m_secondarySortLabel->setBuddy(m_secondarySortCombo);
    topRow->addWidget(m_secondarySortCombo);

    m_secondaryOrderButton = new QToolButton(m_cardFrame);
    m_secondaryOrderButton->setAutoRaise(true);
    m_secondaryOrderButton->setAccessibleName(tr("Toggle secondary sort order"));
    topRow->addWidget(m_secondaryOrderButton);

    topRow->addStretch(1);

    m_resetButton = new QPushButton(m_cardFrame);
    m_resetButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear")));
    m_resetButton->setAccessibleName(tr("Reset filters"));
    topRow->addWidget(m_resetButton);

    cardLayout->addLayout(topRow);

    // Row 2+: Collapsible filter controls
    m_filterContainer = new QWidget(m_cardFrame);
    auto* filterVBox = new QVBoxLayout(m_filterContainer);
    filterVBox->setContentsMargins(0, 2, 0, 2);
    filterVBox->setSpacing(6);

    auto* filterRow1 = new QHBoxLayout();
    filterRow1->setSpacing(6);

    m_keywordLabel = new QLabel(m_filterContainer);
    filterRow1->addWidget(m_keywordLabel);

    m_keywordEdit = new QLineEdit(m_filterContainer);
    m_keywordEdit->setClearButtonEnabled(true);
    m_keywordEdit->setMinimumWidth(160);
    m_keywordEdit->setAccessibleName(tr("Filter keyword"));
    m_keywordLabel->setBuddy(m_keywordEdit);
    filterRow1->addWidget(m_keywordEdit, 1);

    m_siteLabel = new QLabel(m_filterContainer);
    filterRow1->addWidget(m_siteLabel);

    m_siteCombo = new QComboBox(m_filterContainer);
    m_siteCombo->setMinimumWidth(125);
    m_siteCombo->setAccessibleName(tr("Filter by site"));
    m_siteLabel->setBuddy(m_siteCombo);
    filterRow1->addWidget(m_siteCombo);

    m_minSeedersLabel = new QLabel(m_filterContainer);
    filterRow1->addWidget(m_minSeedersLabel);

    m_minSeedersSpin = new QSpinBox(m_filterContainer);
    m_minSeedersSpin->setRange(0, 999999);
    m_minSeedersSpin->setSingleStep(5);
    m_minSeedersSpin->setMinimumWidth(75);
    m_minSeedersSpin->setAccessibleName(tr("Minimum seeders"));
    m_minSeedersLabel->setBuddy(m_minSeedersSpin);
    filterRow1->addWidget(m_minSeedersSpin);

    m_ratedOnlyCheck = new QCheckBox(m_filterContainer);
    m_ratedOnlyCheck->setAccessibleName(tr("Rated results only"));
    filterRow1->addWidget(m_ratedOnlyCheck);

    filterVBox->addLayout(filterRow1);

    auto* filterRow2 = new QHBoxLayout();
    filterRow2->setSpacing(6);

    m_minSizeLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_minSizeLabel);

    m_minSizeSpin = new QDoubleSpinBox(m_filterContainer);
    m_minSizeSpin->setRange(0.0, 10000.0);
    m_minSizeSpin->setDecimals(2);
    m_minSizeSpin->setSingleStep(0.5);
    m_minSizeSpin->setSuffix(QStringLiteral(" GB"));
    m_minSizeSpin->setMinimumWidth(95);
    m_minSizeSpin->setAccessibleName(tr("Minimum file size in GB"));
    m_minSizeLabel->setBuddy(m_minSizeSpin);
    filterRow2->addWidget(m_minSizeSpin);

    m_maxSizeLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_maxSizeLabel);

    m_maxSizeSpin = new QDoubleSpinBox(m_filterContainer);
    m_maxSizeSpin->setRange(0.0, 10000.0);
    m_maxSizeSpin->setDecimals(2);
    m_maxSizeSpin->setSingleStep(1.0);
    m_maxSizeSpin->setSuffix(QStringLiteral(" GB"));
    m_maxSizeSpin->setMinimumWidth(95);
    m_maxSizeSpin->setAccessibleName(tr("Maximum file size in GB"));
    m_maxSizeLabel->setBuddy(m_maxSizeSpin);
    filterRow2->addWidget(m_maxSizeSpin);

    m_videoQualityLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_videoQualityLabel);

    m_videoQualityCombo = new QComboBox(m_filterContainer);
    m_videoQualityCombo->setMinimumWidth(145);
    m_videoQualityCombo->setAccessibleName(tr("Minimum video quality"));
    m_videoQualityLabel->setBuddy(m_videoQualityCombo);
    filterRow2->addWidget(m_videoQualityCombo);

    m_audioQualityLabel = new QLabel(m_filterContainer);
    filterRow2->addWidget(m_audioQualityLabel);

    m_audioQualityCombo = new QComboBox(m_filterContainer);
    m_audioQualityCombo->setMinimumWidth(145);
    m_audioQualityCombo->setAccessibleName(tr("Minimum audio quality"));
    m_audioQualityLabel->setBuddy(m_audioQualityCombo);
    filterRow2->addWidget(m_audioQualityCombo);

    filterRow2->addStretch(1);
    filterVBox->addLayout(filterRow2);

    cardLayout->addWidget(m_filterContainer);

    auto* separator = new QFrame(m_cardFrame);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    cardLayout->addWidget(separator);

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

    connect(m_resetButton, &QPushButton::clicked, this, &FilterSortBarWidget::resetFilters);

    connect(m_keywordEdit, &QLineEdit::textChanged, this, [this](const QString&) { emitFilterChanged(); });
    connect(m_siteCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_minSeedersSpin, &QSpinBox::valueChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_minSizeSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitFilterChanged(); });
    connect(m_maxSizeSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { emitFilterChanged(); });
    connect(m_videoQualityCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_audioQualityCombo, &QComboBox::currentIndexChanged, this, [this](int) { emitFilterChanged(); });
    connect(m_ratedOnlyCheck, &QCheckBox::toggled, this, [this](bool) { emitFilterChanged(); });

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
    m_toggleFiltersButton->setText(expanded ? tr("Filters \u25B4") : tr("Filters \u25BE"));
}

bool FilterSortBarWidget::isExpanded() const noexcept {
    return m_expanded;
}

void FilterSortBarWidget::focusKeywordFilter() {
    if (!m_expanded) {
        setExpanded(true);
    }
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
    m_toggleFiltersButton->setText(m_expanded ? tr("Filters \u25B4") : tr("Filters \u25BE"));
    m_primarySortLabel->setText(tr("Sort:"));
    m_secondarySortLabel->setText(tr("Then:"));
    m_resetButton->setText(tr("Reset Filters"));

    m_keywordLabel->setText(tr("Filter:"));
    m_keywordEdit->setPlaceholderText(tr("Quick filter title, codec, tag..."));
    m_siteLabel->setText(tr("Site:"));
    m_minSeedersLabel->setText(tr("Min Seeders:"));
    m_minSizeLabel->setText(tr("Min Size:"));
    m_maxSizeLabel->setText(tr("Max Size:"));
    m_minSizeSpin->setSpecialValueText(tr("Any"));
    m_maxSizeSpin->setSpecialValueText(tr("Any"));
    m_videoQualityLabel->setText(tr("Video:"));
    m_audioQualityLabel->setText(tr("Audio:"));
    m_ratedOnlyCheck->setText(tr("Rated Only"));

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
}

void FilterSortBarWidget::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void FilterSortBarWidget::emitSortChanged() {
    const auto primary = static_cast<TorrentProxyModel::SortField>(m_primarySortCombo->currentData().toInt());
    const auto secondary = static_cast<TorrentProxyModel::SortField>(m_secondarySortCombo->currentData().toInt());
    emit sortChanged(primary, m_primaryOrder, secondary, m_secondaryOrder);
}

void FilterSortBarWidget::emitFilterChanged() {
    emit filterChanged(currentFilterCriteria());
}

void FilterSortBarWidget::updateOrderButtonText(QToolButton* button, Qt::SortOrder order) {
    if (order == Qt::AscendingOrder) {
        button->setText(tr("\u2191 Asc"));
        button->setToolTip(tr("Ascending order (click to toggle)"));
    } else {
        button->setText(tr("\u2193 Desc"));
        button->setToolTip(tr("Descending order (click to toggle)"));
    }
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
        m_videoQualityCombo->addItem(tr("Any"), 0);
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
        m_audioQualityCombo->addItem(tr("Any"), 0);
        m_audioQualityCombo->addItem(tr("Atmos / Lossless"), 3200);
        m_audioQualityCombo->addItem(tr("Surround 5.1+"), 2100);
        m_audioQualityCombo->addItem(tr("AAC / MP3+"), 800);

        const int idx = m_audioQualityCombo->findData(prevAudio);
        m_audioQualityCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }
}

} // namespace btsearcher

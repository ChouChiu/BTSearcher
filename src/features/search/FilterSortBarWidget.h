// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/search/TorrentProxyModel.h"
#include "shared/domain/SiteConfig.h"

#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

namespace btsearcher {

class FilterSortBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit FilterSortBarWidget(QWidget* parent = nullptr);

    void setSites(const QList<SiteConfig>& sites);
    void syncPrimarySort(TorrentProxyModel::SortField field, Qt::SortOrder order);
    void setExpanded(bool expanded);
    [[nodiscard]] bool isExpanded() const noexcept;
    void focusKeywordFilter();
    [[nodiscard]] TorrentProxyModel::FilterCriteria currentFilterCriteria() const;
    void resetFilters();
    void retranslateUi();

signals:
    void sortChanged(TorrentProxyModel::SortField primary, Qt::SortOrder primaryOrder,
                     TorrentProxyModel::SortField secondary, Qt::SortOrder secondaryOrder);
    void filterChanged(const TorrentProxyModel::FilterCriteria& criteria);

protected:
    void changeEvent(QEvent* event) override;

private:
    void emitSortChanged();
    void emitFilterChanged();
    void updateOrderButtonText(QToolButton* button, Qt::SortOrder order);
    void populateSortCombo(QComboBox* combo, TorrentProxyModel::SortField selected);
    void populateQualityCombos();

    QFrame* m_cardFrame = nullptr;
    QToolButton* m_toggleFiltersButton = nullptr;

    QLabel* m_primarySortLabel = nullptr;
    QComboBox* m_primarySortCombo = nullptr;
    QToolButton* m_primaryOrderButton = nullptr;
    Qt::SortOrder m_primaryOrder = Qt::DescendingOrder;

    QLabel* m_secondarySortLabel = nullptr;
    QComboBox* m_secondarySortCombo = nullptr;
    QToolButton* m_secondaryOrderButton = nullptr;
    Qt::SortOrder m_secondaryOrder = Qt::DescendingOrder;

    QPushButton* m_resetButton = nullptr;

    QWidget* m_filterContainer = nullptr;
    QLabel* m_keywordLabel = nullptr;
    QLineEdit* m_keywordEdit = nullptr;
    QLabel* m_siteLabel = nullptr;
    QComboBox* m_siteCombo = nullptr;
    QLabel* m_minSeedersLabel = nullptr;
    QSpinBox* m_minSeedersSpin = nullptr;
    QLabel* m_minSizeLabel = nullptr;
    QDoubleSpinBox* m_minSizeSpin = nullptr;
    QLabel* m_maxSizeLabel = nullptr;
    QDoubleSpinBox* m_maxSizeSpin = nullptr;
    QLabel* m_videoQualityLabel = nullptr;
    QComboBox* m_videoQualityCombo = nullptr;
    QLabel* m_audioQualityLabel = nullptr;
    QComboBox* m_audioQualityCombo = nullptr;
    QCheckBox* m_ratedOnlyCheck = nullptr;

    QList<SiteConfig> m_sites;
    bool m_expanded = true;
};

} // namespace btsearcher

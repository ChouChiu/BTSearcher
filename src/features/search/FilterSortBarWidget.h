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
class QSpinBox;
class QToolButton;
class QVBoxLayout;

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

    // Detaches the collapsible advanced filter panel so a parent layout can place it full-width below the toolbar row.
    [[nodiscard]] QWidget* detachFilterPanel(QWidget* newParent);
    [[nodiscard]] QWidget* filterPanel() const noexcept;
    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastTopRowFocusWidget() const noexcept;
    [[nodiscard]] QWidget* firstFilterPanelFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFilterPanelFocusWidget() const noexcept;

signals:
    void sortChanged(TorrentProxyModel::SortField primary, Qt::SortOrder primaryOrder,
                     TorrentProxyModel::SortField secondary, Qt::SortOrder secondaryOrder);
    void filterChanged(const TorrentProxyModel::FilterCriteria& criteria);

protected:
    void changeEvent(QEvent* event) override;

private:
    void emitSortChanged();
    void emitFilterChanged();
    [[nodiscard]] int activeAdvancedFilterCount() const;
    void updateFilterControlsState();
    void updateOrderButtonText(QToolButton* button, Qt::SortOrder order);
    void updateControlHeights();
    void updateThemeStyling();
    void populateSortCombo(QComboBox* combo, TorrentProxyModel::SortField selected);
    void populateQualityCombos();

    QFrame* m_cardFrame = nullptr;
    QVBoxLayout* m_cardLayout = nullptr;
    QLineEdit* m_keywordEdit = nullptr;

    QComboBox* m_primarySortCombo = nullptr;
    QToolButton* m_primaryOrderButton = nullptr;
    Qt::SortOrder m_primaryOrder = Qt::DescendingOrder;

    QToolButton* m_toggleFiltersButton = nullptr;
    QToolButton* m_resetButton = nullptr;

    QWidget* m_filterContainer = nullptr;
    QComboBox* m_siteCombo = nullptr;
    QSpinBox* m_minSeedersSpin = nullptr;
    QDoubleSpinBox* m_minSizeSpin = nullptr;
    QLabel* m_sizeRangeDashLabel = nullptr;
    QDoubleSpinBox* m_maxSizeSpin = nullptr;
    QComboBox* m_videoQualityCombo = nullptr;
    QComboBox* m_audioQualityCombo = nullptr;
    QCheckBox* m_ratedOnlyCheck = nullptr;

    QLabel* m_secondarySortLabel = nullptr;
    QComboBox* m_secondarySortCombo = nullptr;
    QToolButton* m_secondaryOrderButton = nullptr;
    Qt::SortOrder m_secondaryOrder = Qt::DescendingOrder;

    QList<SiteConfig> m_sites;
    bool m_expanded = false;
    bool m_updatingTheme = false;
};

} // namespace btsearcher

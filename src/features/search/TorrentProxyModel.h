// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/search/TorrentSortComparator.h"
#include "shared/domain/Category.h"
#include "shared/domain/TorrentResult.h"

#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>
#include <QtTypes>

namespace btsearcher {

class TorrentProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    using SortField = TorrentSortField;

    struct FilterCriteria {
        QString keyword;
        int minSeeders = 0;
        qint64 minSizeBytes = -1;
        qint64 maxSizeBytes = -1;
        int minVideoQualityScore = 0;
        int minAudioQualityScore = 0;
        QSet<QString> allowedProviders;
        Category category = Category::All;
        bool ratedOnly = false;

        bool operator==(const FilterCriteria&) const = default;
    };

    explicit TorrentProxyModel(QObject* parent = nullptr);

    void setPrimarySort(SortField field, Qt::SortOrder order);
    void setSecondarySort(SortField field, Qt::SortOrder order);

    [[nodiscard]] SortField primarySortField() const noexcept;
    [[nodiscard]] Qt::SortOrder primarySortOrder() const noexcept;
    [[nodiscard]] SortField secondarySortField() const noexcept;
    [[nodiscard]] Qt::SortOrder secondarySortOrder() const noexcept;

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void setFilterCriteria(const FilterCriteria& criteria);
    [[nodiscard]] const FilterCriteria& filterCriteria() const noexcept;
    void resetFilters();

    [[nodiscard]] static SortField columnToSortField(int column) noexcept;
    [[nodiscard]] static int sortFieldToColumn(SortField field) noexcept;

signals:
    void primarySortChanged(SortField field, Qt::SortOrder order);

protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    [[nodiscard]] bool lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const override;

private:
    void applySorting();

    SortField m_primaryField = SortField::Seeders;
    Qt::SortOrder m_primaryOrder = Qt::DescendingOrder;
    SortField m_secondaryField = SortField::Rating;
    Qt::SortOrder m_secondaryOrder = Qt::DescendingOrder;
    FilterCriteria m_criteria;
};

} // namespace btsearcher

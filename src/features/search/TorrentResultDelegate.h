// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QStyledItemDelegate>

namespace btsearcher {

class TorrentResultDelegate final : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit TorrentResultDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

} // namespace btsearcher

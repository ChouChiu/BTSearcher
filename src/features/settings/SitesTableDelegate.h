// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QString>
#include <QStyledItemDelegate>

class QComboBox;
class QWidget;

namespace btsearcher {

enum SiteProxyMode {
    ProxyModeFollowGlobal = 0,
    ProxyModeUseGlobal = 1,
    ProxyModeDirect = 2,
};

enum SiteTableColumn {
    ColEnabled = 0,
    ColSite,
    ColUrl,
    ColProxy,
    ColStatus,
    ColTest,
};

[[nodiscard]] int proxyModeForSite(const SiteConfig& site) noexcept;
void applyProxyModeToSite(SiteConfig& site, int mode) noexcept;
[[nodiscard]] QString proxyModeDisplayText(int mode);
[[nodiscard]] QComboBox* createProxyModeCombo(QWidget* parent, int currentMode);

class FluentCheckboxDelegate final : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit FluentCheckboxDelegate(int checkColumn, QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    int m_checkColumn = 0;
};

class SitesTableDelegate final : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit SitesTableDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void setEditorData(QWidget* editor, const QModelIndex& index) const override;
    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override;
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const override;
};

} // namespace btsearcher

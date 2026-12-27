// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SitesTableDelegate.h"

#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>

#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaTheme.h>

namespace btsearcher {
namespace {

void paintFluentCheckbox(QPainter* painter, const QRect& cellRect, bool checked, bool hovered, bool focused,
                         ElaThemeType::ThemeMode mode) {
    const QRectF box(cellRect.center().x() - 9.0, cellRect.center().y() - 9.0, 18.0, 18.0);
    if (checked) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(ElaThemeColor(mode, PrimaryNormal));
        painter->drawRoundedRect(box, 4.0, 4.0);
        QFont iconFont(QStringLiteral("ElaAwesome"));
        iconFont.setPixelSize(11);
        iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);
        painter->setFont(iconFont);
        painter->setPen(ElaThemeColor(mode, BasicTextInvert));
        painter->drawText(box, Qt::AlignCenter, QChar(static_cast<ushort>(ElaIconType::Check)));
    } else {
        painter->setPen(QPen(ElaThemeColor(mode, BasicBorderDeep), 1.2));
        painter->setBrush(hovered ? ElaThemeColor(mode, BasicAltHover) : ElaThemeColor(mode, BasicAltBase));
        painter->drawRoundedRect(box.adjusted(0.6, 0.6, -0.6, -0.6), 4.0, 4.0);
    }
    if (focused) {
        painter->setPen(QPen(ElaThemeColor(mode, PrimaryNormal), 1.6));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(box.adjusted(-3.0, -3.0, 3.0, 3.0), 5.0, 5.0);
    }
}

} // namespace

int proxyModeForSite(const SiteConfig& site) noexcept {
    if (!site.useProxyOverride) {
        return ProxyModeFollowGlobal;
    }
    return site.proxyEnabled ? ProxyModeUseGlobal : ProxyModeDirect;
}

void applyProxyModeToSite(SiteConfig& site, int mode) noexcept {
    if (mode == ProxyModeUseGlobal) {
        site.useProxyOverride = true;
        site.proxyEnabled = true;
    } else if (mode == ProxyModeDirect) {
        site.useProxyOverride = true;
        site.proxyEnabled = false;
    } else {
        site.useProxyOverride = false;
        site.proxyEnabled = true;
    }
}

QString proxyModeDisplayText(int mode) {
    if (mode == ProxyModeUseGlobal) {
        return QApplication::translate("btsearcher::SitesSettingsTab", "Use Proxy");
    }
    if (mode == ProxyModeDirect) {
        return QApplication::translate("btsearcher::SitesSettingsTab", "Direct");
    }
    return QApplication::translate("btsearcher::SitesSettingsTab", "Follow Global");
}

QComboBox* createProxyModeCombo(QWidget* parent, int currentMode) {
    auto* combo = new ElaComboBox(parent);
    combo->addItem(proxyModeDisplayText(ProxyModeFollowGlobal), static_cast<int>(ProxyModeFollowGlobal));
    combo->addItem(proxyModeDisplayText(ProxyModeUseGlobal), static_cast<int>(ProxyModeUseGlobal));
    combo->addItem(proxyModeDisplayText(ProxyModeDirect), static_cast<int>(ProxyModeDirect));
    const int idx = combo->findData(currentMode);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
    combo->setMinimumWidth(116);
    return combo;
}

FluentCheckboxDelegate::FluentCheckboxDelegate(int checkColumn, QObject* parent)
    : QStyledItemDelegate(parent), m_checkColumn(checkColumn) {}

void FluentCheckboxDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                   const QModelIndex& index) const {
    if (index.column() != m_checkColumn) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();
    opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
    const QStyle* st = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
    st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
    const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
    const bool focused = opt.state.testFlag(QStyle::State_HasFocus);
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    paintFluentCheckbox(painter, option.rect, checked, hovered, focused, mode);
    painter->restore();
}

SitesTableDelegate::SitesTableDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void SitesTableDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const int col = index.column();
    if (col != ColEnabled && col != ColUrl && col != ColProxy && col != ColTest) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();
    opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
    const QStyle* st = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
    st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);
    const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
    const bool focused = opt.state.testFlag(QStyle::State_HasFocus);
    const QColor border = focused ? ElaThemeColor(mode, PrimaryNormal) : accessibleBorderColor(dark);

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    if (col == ColEnabled) {
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        paintFluentCheckbox(painter, option.rect, checked, hovered, focused, mode);
    } else if (col == ColUrl) {
        const QRectF pill = QRectF(option.rect).adjusted(4.0, 5.0, -4.0, -5.0);
        const QColor fill = hovered ? ElaThemeColor(mode, BasicHover) : ElaThemeColor(mode, BasicBase);
        painter->setPen(QPen(border, focused ? 1.5 : 1.0));
        painter->setBrush(fill);
        painter->drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);

        const QRect textRect = pill.toRect().adjusted(10, 0, -8, 0);
        painter->setFont(opt.font);
        painter->setPen(ElaThemeColor(mode, BasicText));
        const QString urlText = index.data(Qt::DisplayRole).toString();
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                          opt.fontMetrics.elidedText(urlText, Qt::ElideRight, qMax(0, textRect.width())));
    } else if (col == ColProxy) {
        const QRectF pill = QRectF(option.rect).adjusted(4.0, 5.0, -4.0, -5.0);
        const QColor fill = hovered ? ElaThemeColor(mode, BasicHover) : ElaThemeColor(mode, BasicBase);
        painter->setPen(QPen(border, focused ? 1.5 : 1.0));
        painter->setBrush(fill);
        painter->drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);

        const QRect textRect = pill.toRect().adjusted(10, 0, -24, 0);
        painter->setFont(opt.font);
        painter->setPen(ElaThemeColor(mode, BasicText));
        const QString label = index.data(Qt::DisplayRole).toString();
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                          opt.fontMetrics.elidedText(label, Qt::ElideRight, qMax(0, textRect.width())));

        const QPointF chevronCenter(pill.right() - 14.0, pill.center().y());
        QPainterPath chevron;
        chevron.moveTo(chevronCenter + QPointF(-4.0, -2.0));
        chevron.lineTo(chevronCenter + QPointF(0.0, 2.0));
        chevron.lineTo(chevronCenter + QPointF(4.0, -2.0));
        painter->setPen(QPen(ElaThemeColor(mode, BasicText), 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(chevron);
    } else if (col == ColTest) {
        const QRectF pill = QRectF(option.rect).adjusted(8.0, 6.0, -8.0, -6.0);
        if (hovered || focused) {
            painter->setPen(focused ? QPen(ElaThemeColor(mode, PrimaryNormal), 1.5) : Qt::NoPen);
            painter->setBrush(ElaThemeColor(mode, BasicHoverAlpha));
            painter->drawRoundedRect(pill, 5.0, 5.0);
        }
        painter->setFont(opt.font);
        painter->setPen((hovered || focused) ? ElaThemeColor(mode, PrimaryNormal) : ElaThemeColor(mode, BasicText));
        painter->drawText(pill, Qt::AlignCenter | Qt::TextSingleLine,
                          QApplication::translate("btsearcher::SitesSettingsTab", "Test"));
    }

    painter->restore();
}

QWidget* SitesTableDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem&,
                                          const QModelIndex& index) const {
    if (index.column() != ColUrl) {
        return nullptr;
    }
    auto* edit = new ElaLineEdit(parent);
    edit->setIsClearButtonEnable(false);
    edit->setPlaceholderText(index.data(Qt::UserRole).toString());
    return edit;
}

void SitesTableDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
    if (auto* edit = qobject_cast<QLineEdit*>(editor); edit != nullptr) {
        edit->setText(index.data(Qt::DisplayRole).toString());
        edit->selectAll();
    }
}

void SitesTableDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
    if (auto* edit = qobject_cast<QLineEdit*>(editor); edit != nullptr) {
        const QString edited = edit->text().trimmed();
        const QString fallback = index.data(Qt::UserRole).toString();
        model->setData(index, edited.isEmpty() ? fallback : edited, Qt::DisplayRole);
    }
}

void SitesTableDelegate::updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option,
                                              const QModelIndex&) const {
    if (editor != nullptr) {
        editor->setGeometry(option.rect.adjusted(4, 4, -4, -4));
    }
}

} // namespace btsearcher

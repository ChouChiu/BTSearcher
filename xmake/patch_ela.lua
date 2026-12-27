-- SPDX-License-Identifier: AGPL-3.0-or-later

-- Patches ElaWidgetTools for Qt 6.12 compatibility, crisp HiDPI icon rendering,
-- Wayland popup/border/smooth-scrolling fixes, immutable ElaColorAnimation QHash keys,
-- and static-library export portability.

local function _replace_plain(src, target, replacement)
    local out = {}
    local start = 1
    local tlen = #target
    while true do
        local pos = src:find(target, start, true)
        if not pos then
            table.insert(out, src:sub(start))
            break
        end
        table.insert(out, src:sub(start, pos - 1))
        table.insert(out, replacement)
        start = pos + tlen
    end
    return table.concat(out)
end

local function _write_if_changed(filepath, content)
    if not os.isfile(filepath) or io.readfile(filepath) ~= content then
        io.writefile(filepath, content)
    end
end

function main(ela_root)
    assert(ela_root and os.isdir(ela_root), "ELA source directory is required")
    local ela_dir = path.join(ela_root, "ElaWidgetTools")
    assert(os.isdir(ela_dir), "ElaWidgetTools directory not found under " .. ela_root)

    -- 1. Qt 6.12 stricter QChar constructor compatibility
    local qchar_exprs = {
        "awesome",
        "icon",
        "d->_pAwesome",
        "d->_pElaIcon",
        "node->getAwesome()",
        "suggest->getElaIcon()",
        "_pIsPinned ? ElaIconType::Thumbtack : ElaIconType::Xmark"
    }
    for _, cppfile in ipairs(os.files(path.join(ela_dir, "**.cpp"))) do
        local orig = io.readfile(cppfile)
        local content = orig:gsub("QChar%((ElaIconType::[%w_]+)%)", "QChar(static_cast<ushort>(%1))")
        for _, expr in ipairs(qchar_exprs) do
            content = _replace_plain(content, "QChar(" .. expr .. ")", "QChar(static_cast<ushort>(" .. expr .. "))")
        end
        if content ~= orig then
            io.writefile(cppfile, content)
        end
    end

    -- 2. Static library export header portability (Windows/MSVC & POSIX)
    local export_h = path.join(ela_dir, "ElaWidgetToolsExport.h")
    if os.isfile(export_h) then
        local new_export = [[#ifndef ELAWORKSPACE_ELAWIDGETTOOLS_ELAWIDGETTOOLSEXPORT_H_
#define ELAWORKSPACE_ELAWIDGETTOOLS_ELAWIDGETTOOLSEXPORT_H_

#include <QtCore/qglobal.h>

#if defined(ELAWIDGETTOOLS_STATIC)
#define ELA_EXPORT
#elif defined(ELAWIDGETTOOLS_LIBRARY)
#define ELA_EXPORT Q_DECL_EXPORT
#else
#define ELA_EXPORT Q_DECL_IMPORT
#endif

#endif // ELAWORKSPACE_ELAWIDGETTOOLS_ELAWIDGETTOOLSEXPORT_H_
]]
        _write_if_changed(export_h, new_export)
    end

    -- 3. Missing Qt 6.12 includes
    local appbar_priv_h = path.join(ela_dir, "private", "ElaAppBarPrivate.h")
    if os.isfile(appbar_priv_h) then
        local hdr = io.readfile(appbar_priv_h)
        if not hdr:find("#include <QPoint>", 1, true) then
            hdr = _replace_plain(hdr, '#include "ElaPropertyMacro.h"', '#include "ElaPropertyMacro.h"\n#include <QPoint>')
            io.writefile(appbar_priv_h, hdr)
        end
    end

    local theme_priv_cpp = path.join(ela_dir, "private", "ElaThemePrivate.cpp")
    if os.isfile(theme_priv_cpp) then
        local src = io.readfile(theme_priv_cpp)
        if not src:find("#include <QIODevice>", 1, true) then
            src = _replace_plain(src, '#include "ElaThemePrivate.h"', '#include "ElaThemePrivate.h"\n#include <QIODevice>')
            io.writefile(theme_priv_cpp, src)
        end
    end

    -- 4. High-DPI crisp ElaIcon rendering (3x supersampling with grayscale antialiasing)
    local ela_icon_cpp = path.join(ela_dir, "ElaIcon.cpp")
    if os.isfile(ela_icon_cpp) then
        local new_ela_icon = [[#include "ElaIcon.h"

#include "ElaApplication.h"
#include <QPainter>
#include <QPixmap>
ELA_SINGLETON_CPP(ElaIcon)

namespace {
QIcon renderCrispIcon(ElaIconType::IconName awesome, int pixelSize, int w, int h, const QColor& color, bool hasColor) {
    constexpr int kScale = 3;
    QPixmap pix(w * kScale, h * kScale);
    pix.setDevicePixelRatio(static_cast<qreal>(kScale));
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    if (hasColor) {
        painter.setPen(color);
    }
    QFont iconFont(QStringLiteral("ElaAwesome"));
    iconFont.setPixelSize(pixelSize);
    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);
    painter.setFont(iconFont);
    painter.drawText(QRect(0, 0, w, h), Qt::AlignCenter, QChar(static_cast<ushort>(awesome)));
    return QIcon(pix);
}
}

ElaIcon::ElaIcon() {}
ElaIcon::~ElaIcon() {}

QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome) {
    return renderCrispIcon(awesome, eApp->getFontPixelSize() + 12, 30, 30, QColor(), false);
}
QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome, QColor iconColor) {
    return renderCrispIcon(awesome, eApp->getFontPixelSize() + 12, 30, 30, iconColor, true);
}
QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome, int pixelSize) {
    return renderCrispIcon(awesome, pixelSize, pixelSize, pixelSize, QColor(), false);
}
QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome, int pixelSize, QColor iconColor) {
    return renderCrispIcon(awesome, pixelSize, pixelSize, pixelSize, iconColor, true);
}
QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome, int pixelSize, int fixedWidth, int fixedHeight) {
    return renderCrispIcon(awesome, pixelSize, fixedWidth, fixedHeight, QColor(), false);
}
QIcon ElaIcon::getElaIcon(ElaIconType::IconName awesome, int pixelSize, int fixedWidth, int fixedHeight, QColor iconColor) {
    return renderCrispIcon(awesome, pixelSize, fixedWidth, fixedHeight, iconColor, true);
}
]]
        _write_if_changed(ela_icon_cpp, new_ela_icon)
    end

    -- 5. Disable RGB subpixel color fringing on ElaAwesome icon fonts
    local icon_btn_cpp = path.join(ela_dir, "ElaIconButton.cpp")
    if os.isfile(icon_btn_cpp) then
        local src = io.readfile(icon_btn_cpp)
        if not src:find("NoSubpixelAntialias", 1, true) then
            src = _replace_plain(src,
                "iconFont.setPixelSize(pixelSize);",
                "iconFont.setPixelSize(pixelSize);\n    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);")
            io.writefile(icon_btn_cpp, src)
        end
    end

    local tool_style_cpp = path.join(ela_dir, "Development", "ElaToolButtonStyle.cpp")
    if os.isfile(tool_style_cpp) then
        local src = io.readfile(tool_style_cpp)
        if not src:find("NoSubpixelAntialias", 1, true) then
            src = _replace_plain(src,
                'QFont iconFont = QFont("ElaAwesome");',
                'QFont iconFont = QFont("ElaAwesome");\n            iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);')
            io.writefile(tool_style_cpp, src)
        end
    end

    -- 6. ElaComboBoxPopup Wayland & opaque rendering fixes
    local combo_popup_cpp = path.join(ela_dir, "Development", "ElaComboBoxPopup.cpp")
    if os.isfile(combo_popup_cpp) then
        local src = io.readfile(combo_popup_cpp)
        if not src:find("btsearcher_elaComboIsWayland", 1, true) then
            src = _replace_plain(src,
                "#include <QWindow>",
                '#include <QWindow>\n#include <QFontMetrics>\n#include <QGuiApplication>\n\nnamespace {\nbool btsearcher_elaComboIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaComboMargins() {\n    return btsearcher_elaComboIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}')
            src = _replace_plain(src,
                'container->setObjectName("ElaComboBoxContainer");',
                'container->setObjectName("ElaComboBoxContainer");\n        container->setAutoFillBackground(false);\n        container->setStyleSheet(QString());')
            src = _replace_plain(src,
                "layout->setContentsMargins(eTheme->getShadowMargins());",
                "layout->setContentsMargins(btsearcher_elaComboIsWayland() ? QMargins(1, 3, 1, 3) : btsearcher_elaComboMargins());")
            src = _replace_plain(src,
                "_isDropDown = isDropDown || _comboBox->isEditable();",
                "_isDropDown = isDropDown || _comboBox->isEditable() || btsearcher_elaComboIsWayland();")
            src = _replace_plain(src,
                "const QMargins margins = eTheme->getShadowMargins();",
                "const QMargins margins = btsearcher_elaComboMargins();")
            src = _replace_plain(src,
                "    int popupHeight = margins.top() + margins.bottom();",
                "    const int btsearcher_comboInnerPad = btsearcher_elaComboIsWayland() ? 3 : 0;\n    int popupHeight = margins.top() + margins.bottom() + btsearcher_comboInnerPad * 2;")
            src = _replace_plain(src,
                "    view->setGeometry(_fullBodyRect);",
                "    view->setGeometry(_fullBodyRect.adjusted(btsearcher_elaComboIsWayland() ? 1 : 0, btsearcher_comboInnerPad, btsearcher_elaComboIsWayland() ? -1 : 0, -btsearcher_comboInnerPad));")
            src = _replace_plain(src,
                "const int popupWidth = qMin(_comboBox->width() + margins.left() + margins.right(), availableRect.width());",
                "int desiredBodyWidth = _comboBox->width();\n    const QFontMetrics itemFm(view->font());\n    for (int row = 0; row < _comboBox->count(); ++row) {\n        desiredBodyWidth = qMax(desiredBodyWidth, itemFm.horizontalAdvance(_comboBox->itemText(row)) + 44);\n    }\n    desiredBodyWidth = qMin(desiredBodyWidth, qMax(_comboBox->width(), 340));\n    const int popupWidth = qMin(desiredBodyWidth + margins.left() + margins.right(), availableRect.width());")
            src = _replace_plain(src,
                "_container->move(popupX, popupY);",
                "if (!btsearcher_elaComboIsWayland()) { _container->move(popupX, popupY); }")
            src = _replace_plain(src,
                "if (!ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))",
                "if (btsearcher_elaComboIsWayland() || !ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))")
            src = _replace_plain(src,
                "_fullBodyRect = _container->rect().marginsRemoved(eTheme->getShadowMargins());",
                "_fullBodyRect = _container->rect().marginsRemoved(btsearcher_elaComboMargins());")
            io.writefile(combo_popup_cpp, src)
        end
    end

    -- 7. ElaComboBoxStyle opaque backdrop, zero Wayland margins, selection pill spacing
    local combo_style_cpp = path.join(ela_dir, "Development", "ElaComboBoxStyle.cpp")
    if os.isfile(combo_style_cpp) then
        local src = io.readfile(combo_style_cpp)
        if not src:find("case QStyle::PE_Frame:", 1, true) then
            src = _replace_plain(src,
                "    case QStyle::PE_Widget:\n    case QStyle::PE_PanelLineEdit:",
                "    case QStyle::PE_Widget:\n    case QStyle::PE_Frame:\n    case QStyle::PE_FrameMenu:\n    case QStyle::PE_PanelLineEdit:")
        end
        if not src:find("btsearcher_comboStyleIsWayland", 1, true) then
            src = _replace_plain(src,
                "#include <QStyleOption>",
                '#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_comboStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\n}')
            src = _replace_plain(src,
                "const QMargins margins = eTheme->getShadowMargins();",
                "const bool isWayland = btsearcher_comboStyleIsWayland();\n            const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();")
            src = _replace_plain(src,
                "if (shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }",
                "if (!isWayland && shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }")
            src = _replace_plain(src,
                "painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), 1));\n            painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase)));",
                "const QColor popupBorder = _themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder);\n            QColor popupFill = ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase));\n            popupFill.setAlpha(255);\n            painter->setPen(QPen(popupBorder, 1));\n            painter->setBrush(popupFill);")
            src = _replace_plain(src,
                [[            int margin = 2;
            painter->save();
            const qreal baseOpacity = painter->opacity();
            painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            painter->setOpacity(baseOpacity * popupOpacity * chromeOpacity);
            painter->setPen(Qt::NoPen);
            QPainterPath path;
            QRect optionRect = option->rect;
            optionRect.adjust(margin, margin, -margin, -margin);
#ifndef Q_OS_WIN
            optionRect.adjust(6, 0, -6, 0);
#endif
            path.addRoundedRect(optionRect, 5, 5);
            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState);
            painter->setBrush(ElaColorAnimation::getColor(widget, background, "ItemBackground", vopt->index));
            painter->drawPath(path);
            if (itemState.testFlag(QStyle::State_Selected))
            {
                painter->setBrush(ElaThemeColor(_themeMode, PrimaryNormal));
                painter->drawRoundedRect(QRectF(optionRect.x() + 3, optionRect.y() + optionRect.height() * 0.2, 3, optionRect.height() * 0.6), 1.5, 1.5);
            }
            // 文字绘制
            painter->setOpacity(baseOpacity * popupOpacity);
            painter->setPen(option->state.testFlag(QStyle::State_Enabled) ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));
            QRect textRect = visualRect(vopt->direction, option->rect, option->rect.adjusted(12, 0, -12, 0));]],
                [[            painter->save();
            const qreal baseOpacity = painter->opacity();
            painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
            painter->setOpacity(baseOpacity * popupOpacity * chromeOpacity);
            painter->setPen(Qt::NoPen);
            QPainterPath path;
            QRect optionRect = option->rect.adjusted(4, 2, -4, -2);
            path.addRoundedRect(optionRect, 5, 5);
            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState);
            painter->setBrush(ElaColorAnimation::getColor(widget, background, "ItemBackground", vopt->index));
            painter->drawPath(path);
            if (itemState.testFlag(QStyle::State_Selected))
            {
                painter->setBrush(ElaThemeColor(_themeMode, PrimaryNormal));
                painter->drawRoundedRect(QRectF(optionRect.x() + 4, optionRect.y() + optionRect.height() * 0.22, 3, optionRect.height() * 0.56), 1.5, 1.5);
            }
            // 文字绘制
            painter->setOpacity(baseOpacity * popupOpacity);
            painter->setPen(option->state.testFlag(QStyle::State_Enabled) ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));
            QRect textRect = visualRect(vopt->direction, option->rect, optionRect.adjusted(14, 0, -10, 0));]])
            io.writefile(combo_style_cpp, src)
        end
    end

    -- 8. ElaMenu & ElaMenuStyle Wayland fixes
    local menu_cpp = path.join(ela_dir, "ElaMenu.cpp")
    if os.isfile(menu_cpp) then
        local src = io.readfile(menu_cpp)
        if not src:find("btsearcher_elaMenuMargins", 1, true) then
            src = _replace_plain(src,
                "#include <QScreen>",
                '#include <QScreen>\nnamespace {\nbool btsearcher_elaMenuIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaMenuMargins() {\n    return btsearcher_elaMenuIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}')
            src = _replace_plain(src,
                "setContentsMargins(eTheme->getShadowMargins());",
                "setContentsMargins(btsearcher_elaMenuMargins());")
            src = _replace_plain(src,
                "const QMargins margins = eTheme->getShadowMargins();",
                "const QMargins margins = btsearcher_elaMenuMargins();")
            src = _replace_plain(src,
                "    move(position);\n    updateGeometry();",
                "    if (!btsearcher_elaMenuIsWayland()) { move(position); }\n    updateGeometry();")
            src = _replace_plain(src,
                "    d->_startShowAnimation(isSlideDown, bodyHeight);",
                "    if (!btsearcher_elaMenuIsWayland()) { d->_startShowAnimation(isSlideDown, bodyHeight); }")
            io.writefile(menu_cpp, src)
        end
    end

    local menu_style_cpp = path.join(ela_dir, "Development", "ElaMenuStyle.cpp")
    if os.isfile(menu_style_cpp) then
        local src = io.readfile(menu_style_cpp)
        if not src:find("btsearcher_elaMenuStyleIsWayland", 1, true) then
            src = _replace_plain(src,
                "#include <QStyleOption>",
                '#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_elaMenuStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\n}')
            src = _replace_plain(src,
                "        const QMargins margins = eTheme->getShadowMargins();\n        eTheme->drawEffectShadow(painter, option->rect, margins, 6);\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBorder));",
                "        const bool isWayland = btsearcher_elaMenuStyleIsWayland();\n        const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n        if (!isWayland) { eTheme->drawEffectShadow(painter, option->rect, margins, 6); }\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(_themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder));")
            src = _replace_plain(src,
                'QFont iconFont("ElaAwesome");',
                'QFont iconFont("ElaAwesome");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);')
            src = _replace_plain(src,
                'QFont iconFont = QFont("ElaAwesome");',
                'QFont iconFont = QFont("ElaAwesome");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);')
            io.writefile(menu_style_cpp, src)
        end
    end

    -- 9. ElaDialog 1px frameless window border on Linux/Wayland
    local ela_dialog_cpp = path.join(ela_dir, "ElaDialog.cpp")
    if os.isfile(ela_dialog_cpp) then
        local src = io.readfile(ela_dialog_cpp)
        if not src:find("btsearcher_dialogBorder", 1, true) then
            src = _replace_plain(src,
                '        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), "Background"));\n        painter.drawRect(rect());',
                '        const QColor btsearcher_dialogBorder = d->_themeMode == ElaThemeType::Dark ? QColor(76, 76, 82) : QColor(206, 210, 218);\n        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), "Background"));\n        painter.drawRect(rect());\n        painter.setPen(QPen(btsearcher_dialogBorder, 1));\n        painter.setBrush(Qt::NoBrush);\n        painter.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));')
            io.writefile(ela_dialog_cpp, src)
        end
    end

    -- 10. ElaAppBar Linux resize border guard & 36px bar geometry
    local ela_appbar_cpp = path.join(ela_dir, "ElaAppBar.cpp")
    if os.isfile(ela_appbar_cpp) then
        local src = io.readfile(ela_appbar_cpp)
        if not src:find("btsearcher_appbar_hover_guard", 1, true) then
            src = _replace_plain(src,
                "d->_pAppBarHeight = ElaWidgetToolsSize::DefaultControlHeight;",
                "d->_pAppBarHeight = 36;")
            src = _replace_plain(src,
                "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 18, 40, d->_pAppBarHeight, this);",
                "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 15, 44, d->_pAppBarHeight, this);")
            src = _replace_plain(src,
                "    d->_minButton->setFixedSize(40, d->_pAppBarHeight);",
                "    d->_minButton->setFixedSize(42, d->_pAppBarHeight);")
            src = _replace_plain(src,
                "    d->_maxButton->setFixedSize(40, d->_pAppBarHeight);",
                "    d->_maxButton->setFixedSize(42, d->_pAppBarHeight);")
            src = _replace_plain(src,
                "    d->_themeChangeButton->setFixedSize(40, d->_pAppBarHeight);",
                "    d->_themeChangeButton->setFixedSize(42, d->_pAppBarHeight);")
            src = _replace_plain(src,
                "        if (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins))",
                "        bool btsearcher_appbar_hover_guard = false;\n        if (p.y() >= 0 && p.y() < height()) {\n            const QPoint barPos = mapFrom(window(), p);\n            for (QWidget* clientBtn : d->_clientWidgetList) {\n                if (clientBtn && clientBtn->isVisible() && clientBtn->geometry().contains(barPos)) {\n                    btsearcher_appbar_hover_guard = true;\n                    break;\n                }\n            }\n        }\n        if (btsearcher_appbar_hover_guard || (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins)))")
            io.writefile(ela_appbar_cpp, src)
        end
    end

    local ela_appbar_priv_cpp = path.join(ela_dir, "private", "ElaAppBarPrivate.cpp")
    if os.isfile(ela_appbar_priv_cpp) then
        local src = io.readfile(ela_appbar_priv_cpp)
        if not src:find("btsearcher_appbar_center", 1, true) then
            src = _replace_plain(src,
                "    if (widget == _iconLabel || widget == _titleLabel)\n    {\n        vLayout->addSpacing(6);\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();",
                "    const bool btsearcher_appbar_center = (widget == _iconLabel || widget == _titleLabel);\n    if (btsearcher_appbar_center)\n    {\n        vLayout->addStretch();\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();")
            io.writefile(ela_appbar_priv_cpp, src)
        end
    end

    -- 11. ElaMessageBar hardcoded Windows font fix
    local msg_bar_cpp = path.join(ela_dir, "ElaMessageBar.cpp")
    if os.isfile(msg_bar_cpp) then
        local src = io.readfile(msg_bar_cpp)
        if src:find("微软雅黑", 1, true) then
            src = _replace_plain(src, 'setFont(QFont("微软雅黑"));', "setFont(QApplication::font());")
            io.writefile(msg_bar_cpp, src)
        end
    end

    -- 12. ElaTableViewStyle upgrades
    local table_style_cpp = path.join(ela_dir, "Development", "ElaTableViewStyle.cpp")
    if os.isfile(table_style_cpp) then
        local src = io.readfile(table_style_cpp)
        if not src:find("btsearcher_table_style_v2", 1, true) then
            src = _replace_plain(src,
                "#include <QStyleOptionViewItem>",
                "#include <QStyleOptionViewItem>\n#include <QTableView>")
            src = _replace_plain(src,
                "const ElaTableView* tabView = dynamic_cast<const ElaTableView*>(widget);",
                "const QTableView* tabView = qobject_cast<const QTableView*>(widget); // btsearcher_table_style_v2")
            src = _replace_plain(src,
                "    case QStyle::PE_Widget:\n    {\n        return;\n    }",
                "    case QStyle::PE_Widget:\n    case QStyle::PE_FrameFocusRect:\n    {\n        return;\n    }")
            src = _replace_plain(src,
                "painter->drawRoundedRect(frameRect, 3, 3);",
                "painter->drawRoundedRect(frameRect, 6, 6);")
            src = _replace_plain(src,
                "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->restore();",
                "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();")
            src = _replace_plain(src,
                '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderEmptyBackground"));\n        painter->drawRect(frameRect);\n        painter->restore();',
                '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderEmptyBackground"));\n        painter->drawRect(frameRect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(frameRect.bottomLeft(), frameRect.bottomRight());\n        painter->restore();')
            src = _replace_plain(src,
                "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(ElaThemeColor(_themeMode, BasicText));",
                "            if (!vopt->text.isEmpty())\n            {\n                QColor fgColor = ElaThemeColor(_themeMode, BasicText);\n                const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                if (fgVar.canConvert<QBrush>()) {\n                    const QColor c = fgVar.value<QBrush>().color();\n                    if (c.isValid()) fgColor = c;\n                } else if (fgVar.canConvert<QColor>()) {\n                    const QColor c = fgVar.value<QColor>();\n                    if (c.isValid()) fgColor = c;\n                }\n                painter->setPen(fgColor);")
            io.writefile(table_style_cpp, src)
        end
    end

    -- 13. ElaTreeViewStyle upgrades
    local tree_style_cpp = path.join(ela_dir, "Development", "ElaTreeViewStyle.cpp")
    if os.isfile(tree_style_cpp) then
        local src = io.readfile(tree_style_cpp)
        if not src:find("btsearcher_tree_style_v2", 1, true) then
            src = _replace_plain(src,
                "    case QStyle::PE_Frame:\n    {\n        return;\n    }",
                "    case QStyle::PE_Frame:\n    case QStyle::PE_FrameFocusRect:\n    {\n        return;\n    }")
            src = _replace_plain(src,
                "painter->drawRoundedRect(frameRect, 3, 3);",
                "painter->drawRoundedRect(frameRect, 6, 6);")
            src = _replace_plain(src,
                '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderBackground"));\n        painter->drawRect(option->rect);\n        painter->restore();',
                '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderBackground"));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();')
            src = _replace_plain(src,
                "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));\n                painter->drawText(textRect, vopt->displayAlignment, vopt->text);\n            }",
                "            if (!vopt->text.isEmpty())\n            {\n                // btsearcher_tree_style_v2\n                QColor fgColor = isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable);\n                if (isEnable) {\n                    const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                    if (fgVar.canConvert<QBrush>()) {\n                        const QColor c = fgVar.value<QBrush>().color();\n                        if (c.isValid()) fgColor = c;\n                    } else if (fgVar.canConvert<QColor>()) {\n                        const QColor c = fgVar.value<QColor>();\n                        if (c.isValid()) fgColor = c;\n                    }\n                }\n                painter->setPen(fgColor);\n                QString text = vopt->text;\n                text.replace('\\n', ' ').replace('\\r', ' ');\n                painter->setFont(vopt->font);\n                const QRect clippedTextRect = textRect.intersected(itemRect).adjusted(0, 0, -6, 0);\n                painter->drawText(clippedTextRect, vopt->displayAlignment | Qt::TextSingleLine, vopt->fontMetrics.elidedText(text, vopt->textElideMode, qMax(0, clippedTextRect.width())));\n            }")
            io.writefile(tree_style_cpp, src)
        end
    end

    -- 14. ElaControlStyle subpixel corner fix
    local ctrl_style_cpp = path.join(ela_dir, "Development", "ElaControlStyle.cpp")
    if os.isfile(ctrl_style_cpp) then
        local src = io.readfile(ctrl_style_cpp)
        if not src:find("const QRectF frameRect = rect.adjusted", 1, true) then
            src = _replace_plain(src,
                "    radius = qBound(0.0, radius, qMin(rect.width(), rect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(rect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = rect.adjusted(1, 1, -1, -1);",
                "    const QRectF frameRect = rect.adjusted(0.5, 0.5, -0.5, -0.5);\n    radius = qBound(0.0, radius, qMin(frameRect.width(), frameRect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(frameRect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = frameRect.adjusted(1, 1, -1, -1);")
            src = _replace_plain(src,
                "    if (isEnabled)\n    {\n        // 输入框在明暗主题下都保留中性底线 与按钮的高光方向独立\n        QLinearGradient gradient(0, rect.bottom(), 0, rect.bottom() - 2);\n        gradient.setColorAt(0.5, ElaThemeColor(themeMode, BasicBorderDeep));\n        gradient.setColorAt(1, stroke);\n        borderBrush = gradient;\n    }",
                "    if (isEnabled)\n    {\n        borderBrush = stroke;\n    }")
            io.writefile(ctrl_style_cpp, src)
        end
    end

    -- 15. ElaCheckBoxStyle CJK right-edge clipping fix
    local check_style_cpp = path.join(ela_dir, "Development", "ElaCheckBoxStyle.cpp")
    if os.isfile(check_style_cpp) then
        local src = io.readfile(check_style_cpp)
        if not src:find("adjusted(0, 0, 8, 0)", 1, true) then
            src = _replace_plain(src,
                "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget);",
                "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget).adjusted(0, 0, 8, 0);")
            io.writefile(check_style_cpp, src)
        end
    end

    -- 16. ElaColorAnimation immutable QHash key & O(1) lookup cache
    local color_anim_h = path.join(ela_dir, "Development", "ElaColorAnimation.h")
    if os.isfile(color_anim_h) then
        local src = io.readfile(color_anim_h)
        if not src:find("btsearcher_immutable_color_key", 1, true) then
            src = _replace_plain(src,
                [[    struct ColorKey {
        QByteArray role;                 // 控件内绘制区域的稳定名称
        QPersistentModelIndex index;     // 模型项身份 随模型行移动保持关联
        const QObject* subject{nullptr}; // QAction 等对象的身份 不参与所有权

        bool operator==(const ColorKey& other) const;
        friend uint qHash(const ColorKey& key, uint seed)
        {
            return ::qHash(key.role, seed) ^ ::qHash(key.index, seed) ^ ::qHash(key.subject, seed);
        }
    };]],
                [[    // btsearcher_immutable_color_key
    struct ColorKey {
        QByteArray role;
        int row{-1};
        int column{-1};
        quintptr internalId{0};
        const QAbstractItemModel* model{nullptr};
        const QObject* subject{nullptr};

        bool operator==(const ColorKey& other) const;
        friend size_t qHash(const ColorKey& key, size_t seed = 0)
        {
            return qHashMulti(seed, key.role, key.row, key.column, key.internalId, key.model, key.subject);
        }
    };]])
            src = _replace_plain(src,
                "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项",
                "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项\n        QPersistentModelIndex persistentIndex; // 仅用于清理失效条目 不参与哈希")
            src = _replace_plain(src,
                "    QColor _getColor(const ColorKey& key, const QColor& target, bool isImmediate);",
                "    QColor _getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate);")
            io.writefile(color_anim_h, src)
        end
    end

    local color_anim_cpp = path.join(ela_dir, "Development", "ElaColorAnimation.cpp")
    if os.isfile(color_anim_cpp) then
        local src = io.readfile(color_anim_cpp)
        if not src:find("btsearcher_immutable_color_key", 1, true) then
            src = _replace_plain(src,
                "    return _getAnimation(widget)->_getColor({role, QPersistentModelIndex(index), subject}, target, isImmediate);",
                "    // btsearcher_immutable_color_key\n    ColorKey key{role, index.isValid() ? index.row() : -1, index.isValid() ? index.column() : -1, index.isValid() ? index.internalId() : 0, index.isValid() ? index.model() : nullptr, subject};\n    return _getAnimation(widget)->_getColor(key, index, target, isImmediate);")
            src = _replace_plain(src,
                "        if ((color.isModelItem && !it.key().index.isValid()) || (it.key().subject && !color.subject))",
                "        if ((color.isModelItem && !color.persistentIndex.isValid()) || (it.key().subject && !color.subject))")
            src = _replace_plain(src,
                "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && index == other.index && subject == other.subject;\n}",
                "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && row == other.row && column == other.column && internalId == other.internalId && model == other.model && subject == other.subject;\n}")
            src = _replace_plain(src,
                "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QColor& target, bool isImmediate)",
                "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate)")
            src = _replace_plain(src,
                "        color.subject = key.subject;\n        color.isModelItem = key.index.isValid();",
                "        color.subject = key.subject;\n        color.persistentIndex = QPersistentModelIndex(rawIndex);\n        color.isModelItem = rawIndex.isValid();")
            src = _replace_plain(src,
                "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.key().index.isValid()) || (it.key().subject && !it.value().subject))",
                "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.value().persistentIndex.isValid()) || (it.key().subject && !it.value().subject))")
        end
        if not src:find("btsearcher_fast_anim_cache", 1, true) then
            src = _replace_plain(src,
                "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    auto* animation = widget->findChild<ElaColorAnimation*>(QString(), Qt::FindDirectChildrenOnly);\n    if (!animation)\n    {\n        animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    }\n    return animation;\n}",
                "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    // btsearcher_fast_anim_cache\n    static QHash<const QWidget*, ElaColorAnimation*> cache;\n    if (auto it = cache.constFind(widget); it != cache.constEnd()) {\n        return it.value();\n    }\n    auto* animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    cache.insert(widget, animation);\n    QObject::connect(animation, &QObject::destroyed, [widget]() { cache.remove(widget); });\n    return animation;\n}")
        end
        io.writefile(color_anim_cpp, src)
    end

    -- 17. High-refresh-rate seamless smooth scrolling
    local scroll_anim_h = path.join(ela_dir, "Development", "ElaScrollAnimation.h")
    if os.isfile(scroll_anim_h) then
        local new_scroll_anim_h = [[#ifndef ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_
#define ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_

#include "ElaWidgetToolsExport.h"

#include <QAbstractAnimation>
#include <QElapsedTimer>
#include <QPointF>
#include <QTimer>

// 高刷新率平滑惯性滚动（同步显示器刷新率，连续滚轮无重置卡顿）
class ELA_EXPORT ElaScrollAnimation : public QAbstractAnimation
{
    Q_OBJECT
public:
    explicit ElaScrollAnimation(QObject* parent = nullptr);
    int duration() const override;
    QPointF getPosition() const;
    QPointF getTargetPosition() const;
    bool scrollBy(const QPointF& movement, const QPointF& position, const QPointF& minimum, const QPointF& maximum, qreal speedLimit = 20);

Q_SIGNALS:
    Q_SIGNAL void positionChanged(QPointF position);

protected:
    void updateCurrentTime(int currentTime) override;
    void updateState(QAbstractAnimation::State newState, QAbstractAnimation::State oldState) override;

private:
    static constexpr qreal _velocityPerPixel{6.5};
    static constexpr qreal _minimumVelocity{16.0};
    static qreal _getTarget(qreal movement, qreal current, qreal pending, qreal minimum, qreal maximum, qreal speedLimit);
    static qreal _getDuration(qreal distance);
    static qreal _getPosition(qreal start, qreal target, qreal elapsed);
    void _onFrameTick();
    int _resolveFrameIntervalMs() const;

    QTimer* _frameTimer{nullptr};
    QElapsedTimer _frameClock;
    QPointF _startPosition;
    QPointF _targetPosition;
    QPointF _position;
    qreal _durationSec{0.0};
    int _duration{0};
};

#endif //ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_
]]
        _write_if_changed(scroll_anim_h, new_scroll_anim_h)
    end

    local scroll_anim_cpp = path.join(ela_dir, "Development", "ElaScrollAnimation.cpp")
    if os.isfile(scroll_anim_cpp) then
        local new_scroll_anim_cpp = [[#include "ElaScrollAnimation.h"

#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <cmath>

ElaScrollAnimation::ElaScrollAnimation(QObject* parent)
    : QAbstractAnimation(parent)
{
    _frameTimer = new QTimer(this);
    _frameTimer->setTimerType(Qt::PreciseTimer);
    connect(_frameTimer, &QTimer::timeout, this, &ElaScrollAnimation::_onFrameTick);
}

int ElaScrollAnimation::duration() const
{
    return -1;
}

QPointF ElaScrollAnimation::getPosition() const
{
    return _position;
}

QPointF ElaScrollAnimation::getTargetPosition() const
{
    return _targetPosition;
}

bool ElaScrollAnimation::scrollBy(const QPointF& movement, const QPointF& position, const QPointF& minimum, const QPointF& maximum, qreal speedLimit)
{
    const bool running = (state() == Running) && _frameTimer->isActive();
    if (running)
    {
        // 先推进到当前时刻，保证连续滚动衔接零跳变
        const qreal elapsed = _frameClock.nsecsElapsed() / 1e9;
        _position = {
            _getPosition(_startPosition.x(), _targetPosition.x(), elapsed),
            _getPosition(_startPosition.y(), _targetPosition.y(), elapsed)};
    }
    const auto current = running ? _position : position;
    const auto pending = running ? _targetPosition : current;

    const QPointF nextTarget{
        _getTarget(movement.x(), current.x(), pending.x(), minimum.x(), maximum.x(), speedLimit),
        _getTarget(movement.y(), current.y(), pending.y(), minimum.y(), maximum.y(), speedLimit)};
    const qreal durSec = qMax(_getDuration(nextTarget.x() - current.x()), _getDuration(nextTarget.y() - current.y()));
    if (durSec <= 0.001)
    {
        if (!running)
        {
            return false;
        }
        _position = nextTarget;
        _targetPosition = nextTarget;
        Q_EMIT positionChanged(_position);
        stop();
        return true;
    }

    _startPosition = current;
    _position = current;
    _targetPosition = nextTarget;
    _durationSec = durSec;
    _duration = static_cast<int>(std::ceil(1000.0 * durSec));
    _frameClock.restart();

    const int intervalMs = _resolveFrameIntervalMs();
    if (_frameTimer->interval() != intervalMs)
    {
        _frameTimer->setInterval(intervalMs);
    }
    if (!running)
    {
        start();
        _frameTimer->start(intervalMs);
    }
    return true;
}

void ElaScrollAnimation::updateCurrentTime(int)
{
}

void ElaScrollAnimation::updateState(QAbstractAnimation::State newState, QAbstractAnimation::State oldState)
{
    QAbstractAnimation::updateState(newState, oldState);
    if (newState != Running && _frameTimer && _frameTimer->isActive())
    {
        _frameTimer->stop();
    }
}

void ElaScrollAnimation::_onFrameTick()
{
    if (state() != Running)
    {
        _frameTimer->stop();
        return;
    }
    const qreal elapsed = _frameClock.nsecsElapsed() / 1e9;
    if (elapsed >= _durationSec)
    {
        _position = _targetPosition;
        Q_EMIT positionChanged(_position);
        stop();
        return;
    }
    _position = {
        _getPosition(_startPosition.x(), _targetPosition.x(), elapsed),
        _getPosition(_startPosition.y(), _targetPosition.y(), elapsed)};
    Q_EMIT positionChanged(_position);
}

int ElaScrollAnimation::_resolveFrameIntervalMs() const
{
    QScreen* screen = nullptr;
    for (QObject* p = parent(); p != nullptr; p = p->parent())
    {
        if (auto* w = qobject_cast<QWidget*>(p); w != nullptr && w->screen() != nullptr)
        {
            screen = w->screen();
            break;
        }
    }
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    const qreal hz = (screen && screen->refreshRate() > 1.0) ? qBound(60.0, screen->refreshRate(), 240.0) : 120.0;
    return qBound(4, qRound(1000.0 / qMax(hz, 120.0)), 8);
}

qreal ElaScrollAnimation::_getTarget(qreal movement, qreal current, qreal pending, qreal minimum, qreal maximum, qreal speedLimit)
{
    if ((pending - current) * movement < 0 || (movement != 0 && qAbs(pending - current) > qAbs(movement) * speedLimit))
    {
        pending = current;
    }
    return qBound(minimum, pending + movement, maximum);
}

qreal ElaScrollAnimation::_getDuration(qreal distance)
{
    if (qAbs(distance) < 0.5)
    {
        return 0.0;
    }
    return std::log1p(qAbs(distance) * _velocityPerPixel / _minimumVelocity) / _velocityPerPixel;
}

qreal ElaScrollAnimation::_getPosition(qreal start, qreal target, qreal elapsed)
{
    const qreal distance = target - start;
    if (qAbs(distance) < 0.5 || elapsed >= _getDuration(distance))
    {
        return target;
    }
    const qreal velocity = distance * _velocityPerPixel + std::copysign(_minimumVelocity, distance);
    return start - velocity * std::expm1(-_velocityPerPixel * elapsed) / _velocityPerPixel;
}
]]
        _write_if_changed(scroll_anim_cpp, new_scroll_anim_cpp)
    end

    -- 18. ElaScrollBar Wayland wheel handling & rangeChanged guard
    local scroll_bar_cpp = path.join(ela_dir, "ElaScrollBar.cpp")
    if os.isfile(scroll_bar_cpp) then
        local src = io.readfile(scroll_bar_cpp)
        if not src:find("btsearcher_wayland_smooth_wheel", 1, true) then
            src = _replace_plain(src,
                "#include <QWheelEvent>",
                "#include <QWheelEvent>\n#include <QInputDevice>")
            src = _replace_plain(src,
                [[    const bool pixelInput = !event->pixelDelta().isNull();
    const auto delta = pixelInput ? event->pixelDelta() : event->angleDelta();
    const int movement = orientation() == Qt::Horizontal && delta.x() != 0 ? delta.x() : delta.y();
    if (movement == 0)
    {
        event->ignore();
        return;
    }
    if (pixelInput)
    {
        d->_scrollAnimation->stop();
        const QScopedValueRollback<bool> updating(d->_isUpdatingScroll, true);
        d->_pixelRemainder -= movement / d->_getScrollScale();
        const int steps = static_cast<int>(d->_pixelRemainder);
        d->_pixelRemainder -= steps;
        const int previous = value();
        setValue(previous + steps);
        event->setAccepted(value() != previous || (movement < 0 ? value() < maximum() : value() > minimum()));
    }
    else
    {
        const qreal steps = -movement / 120.0;
        const bool pageScroll = event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::ShiftModifier);
        const qreal distance = pageScroll ? qBound(-1.0, steps, 1.0) * pageStep() : steps * QApplication::wheelScrollLines() * singleStep();
        event->setAccepted(d->_scroll(distance));
    }]],
                [[    // btsearcher_wayland_smooth_wheel_v2
    const QPoint ang = event->angleDelta();
    const QPoint pix = event->pixelDelta();
    const bool isDiscreteWheelDetent = !ang.isNull() && ((qAbs(ang.y()) >= 120 || qAbs(ang.x()) >= 120) || (ang.y() != 0 && (qAbs(ang.y()) % 120) == 0) || (ang.x() != 0 && (qAbs(ang.x()) % 120) == 0));
    const bool isTouchInput = !isDiscreteWheelDetent && (event->deviceType() == QInputDevice::DeviceType::TouchPad || event->deviceType() == QInputDevice::DeviceType::TouchScreen || event->phase() == Qt::ScrollMomentum || (event->source() == Qt::MouseEventSynthesizedBySystem && !pix.isNull()));
    const bool pixelInput = isTouchInput && !pix.isNull();
    const bool useAngle = !pixelInput && !ang.isNull();
    const auto delta = (pixelInput || !useAngle) ? pix : ang;
    const int movement = orientation() == Qt::Horizontal && delta.x() != 0 ? delta.x() : delta.y();
    if (movement == 0)
    {
        event->ignore();
        return;
    }
    if (pixelInput)
    {
        d->_scrollAnimation->stop();
        const QScopedValueRollback<bool> updating(d->_isUpdatingScroll, true);
        d->_pixelRemainder -= movement / d->_getScrollScale();
        const int steps = static_cast<int>(d->_pixelRemainder);
        d->_pixelRemainder -= steps;
        const int previous = value();
        setValue(previous + steps);
        event->setAccepted(value() != previous || (movement < 0 ? value() < maximum() : value() > minimum()));
    }
    else
    {
        const qreal steps = useAngle ? (-movement / 120.0) : (-movement / 40.0);
        const bool pageScroll = event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::ShiftModifier);
        const qreal scale = d->_getScrollScale();
        const qreal stepUnit = (scale <= 1.5) ? qMax(static_cast<qreal>(singleStep()), 32.0) : qMax(1.0, static_cast<qreal>(singleStep()));
        const qreal distance = pageScroll ? qBound(-1.0, steps, 1.0) * pageStep() : steps * QApplication::wheelScrollLines() * stepUnit;
        event->setAccepted(d->_scroll(distance));
    }]])
            io.writefile(scroll_bar_cpp, src)
        end
    end

    local scroll_bar_priv_cpp = path.join(ela_dir, "private", "ElaScrollBarPrivate.cpp")
    if os.isfile(scroll_bar_priv_cpp) then
        local src = io.readfile(scroll_bar_priv_cpp)
        if not src:find("btsearcher_preserve_scroll_anim", 1, true) then
            src = _replace_plain(src,
                "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    _scrollAnimation->stop();",
                "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    // btsearcher_preserve_scroll_anim\n    if (max <= min || q->value() > max || q->value() < min) { _scrollAnimation->stop(); }")
            io.writefile(scroll_bar_priv_cpp, src)
        end
    end

    -- 19. ElaTableView hover-row guard & ElaTreeView scrollbar range anim
    local table_view_cpp = path.join(ela_dir, "ElaTableView.cpp")
    if os.isfile(table_view_cpp) then
        local src = io.readfile(table_view_cpp)
        if not src:find("btsearcher_hover_row_guard", 1, true) then
            src = _replace_plain(src,
                "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        d->_tableViewStyle->setCurrentHoverRow(indexAt(event->pos()).row());\n        update();\n    }",
                "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        // btsearcher_hover_row_guard\n        const int row = indexAt(event->pos()).row();\n        if (d->_tableViewStyle->getCurrentHoverRow() != row) {\n            d->_tableViewStyle->setCurrentHoverRow(row);\n            viewport()->update();\n        }\n    }")
            io.writefile(table_view_cpp, src)
        end
    end

    local tree_view_cpp = path.join(ela_dir, "ElaTreeView.cpp")
    if os.isfile(tree_view_cpp) then
        local src = io.readfile(tree_view_cpp)
        if not src:find("btsearcher_tree_no_range_anim", 1, true) then
            src = _replace_plain(src,
                "    hScrollBar->setIsAnimation(true);",
                "    // btsearcher_tree_no_range_anim\n    hScrollBar->setIsAnimation(false);")
            src = _replace_plain(src,
                "    vScrollBar->setIsAnimation(true);",
                "    vScrollBar->setIsAnimation(false);")
            io.writefile(tree_view_cpp, src)
        end
    end

    -- 20. Remove Windows YaHei-specific upward text shift in spin boxes
    for _, spin_file in ipairs({"ElaSpinBox.cpp", "ElaDoubleSpinBox.cpp"}) do
        local spin_path = path.join(ela_dir, spin_file)
        if os.isfile(spin_path) then
            local src = io.readfile(spin_path)
            if src:find("padding-bottom:3px;", 1, true) then
                src = _replace_plain(src, "padding-bottom:3px;", "padding-bottom:0px;")
                io.writefile(spin_path, src)
            end
        end
    end
end

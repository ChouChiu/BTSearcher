-- SPDX-License-Identifier: AGPL-3.0-or-later

-- Patches ElaWidgetTools for Qt 6.12 compatibility, crisp HiDPI icon rendering,
-- Wayland popup/border/smooth-scrolling fixes, immutable ElaColorAnimation QHash keys,
-- keyboard accessibility (ElaNavigationBar/ElaNavigationView/footer/tables/trees),
-- WCAG 1.4.11 contrast improvements, and static-library export portability.

local function _assert_file(filepath)
    assert(os.isfile(filepath), "patch_ela: expected ElaWidgetTools file not found: " .. tostring(filepath))
    return filepath
end

local function _replace_plain_optional(src, target, replacement)
    local out = {}
    local start = 1
    local tlen = #target
    local count = 0
    while true do
        local pos = src:find(target, start, true)
        if not pos then
            table.insert(out, src:sub(start))
            break
        end
        table.insert(out, src:sub(start, pos - 1))
        table.insert(out, replacement)
        start = pos + tlen
        count = count + 1
    end
    return table.concat(out), count
end

local function _replace_plain(src, target, replacement, context)
    assert(type(target) == "string" and #target > 0, "patch_ela: target must be a non-empty string")
    assert(type(replacement) == "string", "patch_ela: replacement must be a string")

    local is_insertion = (replacement:find(target, 1, true) ~= nil)
    if is_insertion and src:find(replacement, 1, true) then
        return src
    end

    local result, count = _replace_plain_optional(src, target, replacement)
    if count > 0 then
        return result
    end

    if not is_insertion and src:find(replacement, 1, true) then
        return src
    end

    local label = context or "unknown file"
    local preview = #target > 240 and (target:sub(1, 240) .. "...") or target
    raise("patch_ela: target snippet not found (and replacement not already present) in %s:\n--- expected ---\n%s", label, preview)
end

local function _write_if_changed(filepath, content)
    _assert_file(filepath)
    if io.readfile(filepath) ~= content then
        io.writefile(filepath, content)
    end
end

local function _patch_file(filepath, patch_fn)
    _assert_file(filepath)
    local orig = io.readfile(filepath)
    local updated = patch_fn(orig, path.filename(filepath))
    if updated ~= orig then
        io.writefile(filepath, updated)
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
    local qchar_patched = 0
    local qchar_already = 0
    for _, cppfile in ipairs(os.files(path.join(ela_dir, "**.cpp"))) do
        local orig = io.readfile(cppfile)
        if orig:find("QChar(static_cast<ushort>(", 1, true) then
            qchar_already = qchar_already + 1
        end
        local content = orig:gsub("QChar%((ElaIconType::[%w_]+)%)", "QChar(static_cast<ushort>(%1))")
        for _, expr in ipairs(qchar_exprs) do
            content = _replace_plain_optional(content, "QChar(" .. expr .. ")", "QChar(static_cast<ushort>(" .. expr .. "))")
        end
        if content ~= orig then
            io.writefile(cppfile, content)
            qchar_patched = qchar_patched + 1
        end
    end
    assert(qchar_patched > 0 or qchar_already > 0,
        "patch_ela: expected Qt 6.12 QChar icon cast targets not found in ElaWidgetTools sources")

    -- 2. Static library export header portability (Windows/MSVC & POSIX)
    _write_if_changed(path.join(ela_dir, "ElaWidgetToolsExport.h"), [[#ifndef ELAWORKSPACE_ELAWIDGETTOOLS_ELAWIDGETTOOLSEXPORT_H_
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
]])

    -- 3. Missing Qt 6.12 includes & WCAG 1.4.11 theme border contrast lift
    _patch_file(path.join(ela_dir, "private", "ElaAppBarPrivate.h"), function (hdr, name)
        return _replace_plain(hdr,
            '#include "ElaPropertyMacro.h"',
            '#include "ElaPropertyMacro.h"\n#include <QPoint>',
            name)
    end)

    _patch_file(path.join(ela_dir, "private", "ElaThemePrivate.cpp"), function (src, name)
        src = _replace_plain(src,
            '#include "ElaThemePrivate.h"',
            '#include "ElaThemePrivate.h"\n#include <QIODevice>',
            name)
        src = _replace_plain(src,
            "        {0x0F000000, 0x12FFFFFF}, // 普通轮廓\n        {0x29000000, 0x18FFFFFF}, // 控件次级轮廓与分隔线",
            "        {0x38000000, 0x38FFFFFF}, // 普通轮廓 (WCAG 1.4.11 contrast lift)\n        {0x42000000, 0x32FFFFFF}, // 控件次级轮廓与分隔线",
            name)
        return src
    end)

    -- 4. High-DPI crisp ElaIcon rendering (3x supersampling with grayscale antialiasing)
    _write_if_changed(path.join(ela_dir, "ElaIcon.cpp"), [[#include "ElaIcon.h"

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
]])

    -- 5. Disable RGB subpixel color fringing on ElaAwesome icon fonts
    _patch_file(path.join(ela_dir, "ElaIconButton.cpp"), function (src, name)
        return _replace_plain(src,
            "iconFont.setPixelSize(pixelSize);",
            "iconFont.setPixelSize(pixelSize);\n    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);",
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaToolButtonStyle.cpp"), function (src, name)
        return _replace_plain(src,
            'QFont iconFont = QFont("ElaAwesome");',
            'QFont iconFont = QFont("ElaAwesome");\n            iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);',
            name)
    end)

    -- 6. ElaComboBoxPopup Wayland & opaque rendering fixes
    _patch_file(path.join(ela_dir, "Development", "ElaComboBoxPopup.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QWindow>",
            '#include <QWindow>\n#include <QFontMetrics>\n#include <QGuiApplication>\n\nnamespace {\nbool btsearcher_elaComboIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaComboMargins() {\n    return btsearcher_elaComboIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}',
            name)
        src = _replace_plain(src,
            'container->setObjectName("ElaComboBoxContainer");',
            'container->setObjectName("ElaComboBoxContainer");\n        container->setAutoFillBackground(false);\n        container->setStyleSheet(QString());',
            name)
        src = _replace_plain(src,
            "layout->setContentsMargins(eTheme->getShadowMargins());",
            "layout->setContentsMargins(btsearcher_elaComboIsWayland() ? QMargins(1, 3, 1, 3) : btsearcher_elaComboMargins());",
            name)
        src = _replace_plain(src,
            "_isDropDown = isDropDown || _comboBox->isEditable();",
            "_isDropDown = isDropDown || _comboBox->isEditable() || btsearcher_elaComboIsWayland();",
            name)
        src = _replace_plain(src,
            "const QMargins margins = eTheme->getShadowMargins();",
            "const QMargins margins = btsearcher_elaComboMargins();",
            name)
        src = _replace_plain(src,
            "    int popupHeight = margins.top() + margins.bottom();",
            "    const int btsearcher_comboInnerPad = btsearcher_elaComboIsWayland() ? 3 : 0;\n    int popupHeight = margins.top() + margins.bottom() + btsearcher_comboInnerPad * 2;",
            name)
        src = _replace_plain(src,
            "    view->setGeometry(_fullBodyRect);",
            "    view->setGeometry(_fullBodyRect.adjusted(btsearcher_elaComboIsWayland() ? 1 : 0, btsearcher_comboInnerPad, btsearcher_elaComboIsWayland() ? -1 : 0, -btsearcher_comboInnerPad));",
            name)
        src = _replace_plain(src,
            "const int popupWidth = qMin(_comboBox->width() + margins.left() + margins.right(), availableRect.width());",
            "int desiredBodyWidth = _comboBox->width();\n    const QFontMetrics itemFm(view->font());\n    for (int row = 0; row < _comboBox->count(); ++row) {\n        desiredBodyWidth = qMax(desiredBodyWidth, itemFm.horizontalAdvance(_comboBox->itemText(row)) + 44);\n    }\n    desiredBodyWidth = qMin(desiredBodyWidth, qMax(_comboBox->width(), 340));\n    const int popupWidth = qMin(desiredBodyWidth + margins.left() + margins.right(), availableRect.width());",
            name)
        src = _replace_plain(src,
            "_container->move(popupX, popupY);",
            "if (!btsearcher_elaComboIsWayland()) { _container->move(popupX, popupY); }",
            name)
        src = _replace_plain(src,
            "if (!ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))",
            "if (btsearcher_elaComboIsWayland() || !ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))",
            name)
        src = _replace_plain(src,
            "_fullBodyRect = _container->rect().marginsRemoved(eTheme->getShadowMargins());",
            "_fullBodyRect = _container->rect().marginsRemoved(btsearcher_elaComboMargins());",
            name)
        return src
    end)

    -- 7. ElaComboBoxStyle opaque backdrop, zero Wayland margins, selection pill spacing
    _patch_file(path.join(ela_dir, "Development", "ElaComboBoxStyle.cpp"), function (src, name)
        src = _replace_plain(src,
            "    case QStyle::PE_Widget:\n    case QStyle::PE_PanelLineEdit:",
            "    case QStyle::PE_Widget:\n    case QStyle::PE_Frame:\n    case QStyle::PE_FrameMenu:\n    case QStyle::PE_PanelLineEdit:",
            name)
        src = _replace_plain(src,
            "#include <QStyleOption>",
            '#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_comboStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\n}',
            name)
        src = _replace_plain(src,
            "const QMargins margins = eTheme->getShadowMargins();",
            "const bool isWayland = btsearcher_comboStyleIsWayland();\n            const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();",
            name)
        src = _replace_plain(src,
            "if (shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }",
            "if (!isWayland && shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }",
            name)
        src = _replace_plain(src,
            "painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), 1));\n            painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase)));",
            "const QColor popupBorder = _themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder);\n            QColor popupFill = ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase));\n            popupFill.setAlpha(255);\n            painter->setPen(QPen(popupBorder, 1));\n            painter->setBrush(popupFill);",
            name)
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
            QRect textRect = visualRect(vopt->direction, option->rect, optionRect.adjusted(14, 0, -10, 0));]],
            name)
        return src
    end)

    -- 8. ElaMenu & ElaMenuStyle Wayland fixes
    _patch_file(path.join(ela_dir, "ElaMenu.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QScreen>",
            '#include <QScreen>\nnamespace {\nbool btsearcher_elaMenuIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaMenuMargins() {\n    return btsearcher_elaMenuIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}',
            name)
        src = _replace_plain(src,
            "setContentsMargins(eTheme->getShadowMargins());",
            "setContentsMargins(btsearcher_elaMenuMargins());",
            name)
        src = _replace_plain(src,
            "const QMargins margins = eTheme->getShadowMargins();",
            "const QMargins margins = btsearcher_elaMenuMargins();",
            name)
        src = _replace_plain(src,
            "    move(position);\n    updateGeometry();",
            "    if (!btsearcher_elaMenuIsWayland()) { move(position); }\n    updateGeometry();",
            name)
        src = _replace_plain(src,
            "    d->_startShowAnimation(isSlideDown, bodyHeight);",
            "    if (!btsearcher_elaMenuIsWayland()) { d->_startShowAnimation(isSlideDown, bodyHeight); }",
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaMenuStyle.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QStyleOption>",
            '#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_elaMenuStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);\n}\n}',
            name)
        src = _replace_plain(src,
            "        const QMargins margins = eTheme->getShadowMargins();\n        eTheme->drawEffectShadow(painter, option->rect, margins, 6);\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBorder));",
            "        const bool isWayland = btsearcher_elaMenuStyleIsWayland();\n        const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n        if (!isWayland) { eTheme->drawEffectShadow(painter, option->rect, margins, 6); }\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(_themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder));",
            name)
        src = _replace_plain(src,
            'QFont iconFont("ElaAwesome");',
            'QFont iconFont("ElaAwesome");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);',
            name)
        src = _replace_plain(src,
            'QFont iconFont = QFont("ElaAwesome");',
            'QFont iconFont = QFont("ElaAwesome");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);',
            name)
        return src
    end)

    -- 9. ElaDialog 1px frameless window border on Linux/Wayland
    _patch_file(path.join(ela_dir, "ElaDialog.cpp"), function (src, name)
        return _replace_plain(src,
            '        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), "Background"));\n        painter.drawRect(rect());',
            '        const QColor btsearcher_dialogBorder = d->_themeMode == ElaThemeType::Dark ? QColor(76, 76, 82) : QColor(206, 210, 218);\n        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), "Background"));\n        painter.drawRect(rect());\n        painter.setPen(QPen(btsearcher_dialogBorder, 1));\n        painter.setBrush(Qt::NoBrush);\n        painter.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));',
            name)
    end)

    -- 10. ElaAppBar Linux resize border guard & 36px bar geometry
    _patch_file(path.join(ela_dir, "ElaAppBar.cpp"), function (src, name)
        src = _replace_plain(src,
            "d->_pAppBarHeight = ElaWidgetToolsSize::DefaultControlHeight;",
            "d->_pAppBarHeight = 36;",
            name)
        src = _replace_plain(src,
            "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 18, 40, d->_pAppBarHeight, this);",
            "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 15, 44, d->_pAppBarHeight, this);",
            name)
        src = _replace_plain(src,
            "    d->_minButton->setFixedSize(40, d->_pAppBarHeight);",
            "    d->_minButton->setFixedSize(42, d->_pAppBarHeight);",
            name)
        src = _replace_plain(src,
            "    d->_maxButton->setFixedSize(40, d->_pAppBarHeight);",
            "    d->_maxButton->setFixedSize(42, d->_pAppBarHeight);",
            name)
        src = _replace_plain(src,
            "    d->_themeChangeButton->setFixedSize(40, d->_pAppBarHeight);",
            "    d->_themeChangeButton->setFixedSize(42, d->_pAppBarHeight);",
            name)
        src = _replace_plain(src,
            "        if (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins))",
            "        bool btsearcher_appbar_hover_guard = false;\n        if (p.y() >= 0 && p.y() < height()) {\n            const QPoint barPos = mapFrom(window(), p);\n            for (QWidget* clientBtn : d->_clientWidgetList) {\n                if (clientBtn && clientBtn->isVisible() && clientBtn->geometry().contains(barPos)) {\n                    btsearcher_appbar_hover_guard = true;\n                    break;\n                }\n            }\n        }\n        if (btsearcher_appbar_hover_guard || (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins)))",
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "private", "ElaAppBarPrivate.cpp"), function (src, name)
        return _replace_plain(src,
            "    if (widget == _iconLabel || widget == _titleLabel)\n    {\n        vLayout->addSpacing(6);\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();",
            "    const bool btsearcher_appbar_center = (widget == _iconLabel || widget == _titleLabel);\n    if (btsearcher_appbar_center)\n    {\n        vLayout->addStretch();\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();",
            name)
    end)

    -- 11. ElaMessageBar hardcoded Windows font fix
    _patch_file(path.join(ela_dir, "ElaMessageBar.cpp"), function (src, name)
        return _replace_plain(src,
            'setFont(QFont("微软雅黑"));',
            "setFont(QApplication::font());",
            name)
    end)

    -- 12. ElaTableViewStyle upgrades & WCAG keyboard focus outline
    _patch_file(path.join(ela_dir, "Development", "ElaTableViewStyle.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QStyleOptionViewItem>",
            "#include <QStyleOptionViewItem>\n#include <QTableView>",
            name)
        src = _replace_plain(src,
            "const ElaTableView* tabView = dynamic_cast<const ElaTableView*>(widget);",
            "const QTableView* tabView = qobject_cast<const QTableView*>(widget); // btsearcher_table_style_v3",
            name)
        src = _replace_plain(src,
            "    case QStyle::PE_Widget:\n    {\n        return;\n    }",
            "    case QStyle::PE_Widget:\n    {\n        return;\n    }\n    case QStyle::PE_FrameFocusRect:\n    {\n        if (ElaControlStyle::shouldDrawKeyboardFocus(option, widget))\n        {\n            ElaControlStyle::drawItemFocusRect(painter, option->rect, _themeMode, 3.0);\n        }\n        return;\n    }",
            name)
        src = _replace_plain(src,
            "painter->drawRoundedRect(frameRect, 3, 3);",
            "painter->drawRoundedRect(frameRect, 6, 6);",
            name)
        src = _replace_plain(src,
            "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->restore();",
            "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();",
            name)
        src = _replace_plain(src,
            '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderEmptyBackground"));\n        painter->drawRect(frameRect);\n        painter->restore();',
            '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderEmptyBackground"));\n        painter->drawRect(frameRect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(frameRect.bottomLeft(), frameRect.bottomRight());\n        painter->restore();',
            name)
        src = _replace_plain(src,
            "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(ElaThemeColor(_themeMode, BasicText));",
            "            if (!vopt->text.isEmpty())\n            {\n                QColor fgColor = ElaThemeColor(_themeMode, BasicText);\n                const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                if (fgVar.canConvert<QBrush>()) {\n                    const QColor c = fgVar.value<QBrush>().color();\n                    if (c.isValid()) fgColor = c;\n                } else if (fgVar.canConvert<QColor>()) {\n                    const QColor c = fgVar.value<QColor>();\n                    if (c.isValid()) fgColor = c;\n                }\n                painter->setPen(fgColor);",
            name)
        src = _replace_plain(src,
            [[            if (vopt->state.testFlag(QStyle::State_Selected))
            {
                if (selectionBehavior == QAbstractItemView::SelectRows && vopt->index.column() == 0)
                {
                    painter->drawRoundedRect(QRectF(itemRect.x() + 3, itemRect.y() + heightOffset, 3, itemRect.height() - 2 * heightOffset), 1.5, 1.5);
                }
            }
            painter->restore();]],
            [[            if (vopt->state.testFlag(QStyle::State_Selected))
            {
                if (selectionBehavior == QAbstractItemView::SelectRows && vopt->index.column() == 0)
                {
                    painter->drawRoundedRect(QRectF(itemRect.x() + 3, itemRect.y() + heightOffset, 3, itemRect.height() - 2 * heightOffset), 1.5, 1.5);
                }
            }
            if (vopt->state.testFlag(QStyle::State_HasFocus) && ElaControlStyle::shouldDrawKeyboardFocus(vopt, widget))
            {
                ElaControlStyle::drawItemFocusRect(painter, itemRect, _themeMode, 3.0);
            }
            painter->restore();]],
            name)
        return src
    end)

    -- 13. ElaTreeViewStyle upgrades & WCAG keyboard focus outline
    _patch_file(path.join(ela_dir, "Development", "ElaTreeViewStyle.cpp"), function (src, name)
        src = _replace_plain(src,
            "    case QStyle::PE_Frame:\n    {\n        return;\n    }",
            "    case QStyle::PE_Frame:\n    {\n        return;\n    }\n    case QStyle::PE_FrameFocusRect:\n    {\n        if (ElaControlStyle::shouldDrawKeyboardFocus(option, widget))\n        {\n            ElaControlStyle::drawItemFocusRect(painter, option->rect.adjusted(0, 2, 0, -2), _themeMode, 4.0);\n        }\n        return;\n    }",
            name)
        src = _replace_plain(src,
            "painter->drawRoundedRect(frameRect, 3, 3);",
            "painter->drawRoundedRect(frameRect, 6, 6);",
            name)
        src = _replace_plain(src,
            '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderBackground"));\n        painter->drawRect(option->rect);\n        painter->restore();',
            '        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), "HeaderBackground"));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();',
            name)
        src = _replace_plain(src,
            "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));\n                painter->drawText(textRect, vopt->displayAlignment, vopt->text);\n            }",
            "            if (!vopt->text.isEmpty())\n            {\n                // btsearcher_tree_style_v3\n                QColor fgColor = isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable);\n                if (isEnable) {\n                    const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                    if (fgVar.canConvert<QBrush>()) {\n                        const QColor c = fgVar.value<QBrush>().color();\n                        if (c.isValid()) fgColor = c;\n                    } else if (fgVar.canConvert<QColor>()) {\n                        const QColor c = fgVar.value<QColor>();\n                        if (c.isValid()) fgColor = c;\n                    }\n                }\n                painter->setPen(fgColor);\n                QString text = vopt->text;\n                text.replace('\\n', ' ').replace('\\r', ' ');\n                painter->setFont(vopt->font);\n                const QRect clippedTextRect = textRect.intersected(itemRect).adjusted(0, 0, -6, 0);\n                painter->drawText(clippedTextRect, vopt->displayAlignment | Qt::TextSingleLine, vopt->fontMetrics.elidedText(text, vopt->textElideMode, qMax(0, clippedTextRect.width())));\n            }",
            name)
        src = _replace_plain(src,
            [[            if (vopt->state.testFlag(QStyle::State_Selected) && (vopt->viewItemPosition == QStyleOptionViewItem::Beginning || vopt->viewItemPosition == QStyleOptionViewItem::OnlyOne))
            {
                painter->drawRoundedRect(QRectF(itemRect.x() + 3, itemRect.y() + heightOffset, 3, itemRect.height() - 2 * heightOffset), 1.5, 1.5);
            }
            painter->restore();]],
            [[            if (vopt->state.testFlag(QStyle::State_Selected) && (vopt->viewItemPosition == QStyleOptionViewItem::Beginning || vopt->viewItemPosition == QStyleOptionViewItem::OnlyOne))
            {
                painter->drawRoundedRect(QRectF(itemRect.x() + 3, itemRect.y() + heightOffset, 3, itemRect.height() - 2 * heightOffset), 1.5, 1.5);
            }
            if (vopt->state.testFlag(QStyle::State_HasFocus) && ElaControlStyle::shouldDrawKeyboardFocus(vopt, widget))
            {
                ElaControlStyle::drawItemFocusRect(painter, itemRect.adjusted(0, 2, 0, -2), _themeMode, 4.0);
            }
            painter->restore();]],
            name)
        return src
    end)

    -- 14. ElaControlStyle subpixel corners, WCAG 1.4.11 selection & input border contrast, keyboard focus helpers
    _patch_file(path.join(ela_dir, "Development", "ElaControlStyle.h"), function (src, name)
        src = _replace_plain(src,
            "class QPainter;\nclass QStyleOptionTab;\nclass QWidget;",
            "class QPainter;\nclass QStyleOption;\nclass QStyleOptionTab;\nclass QWidget;",
            name)
        src = _replace_plain(src,
            "    static void drawInputFrame(QPainter* painter, const QRectF& rect, qreal radius, ElaThemeType::ThemeMode themeMode, QStyle::State state, const QWidget* widget = nullptr, qreal focusProgress = -1);",
            "    static void drawInputFrame(QPainter* painter, const QRectF& rect, qreal radius, ElaThemeType::ThemeMode themeMode, QStyle::State state, const QWidget* widget = nullptr, qreal focusProgress = -1);\n    static bool isKeyboardFocusActive();\n    static bool shouldDrawKeyboardFocus(const QStyleOption* option, const QWidget* widget);\n    static void drawItemFocusRect(QPainter* painter, const QRect& rect, ElaThemeType::ThemeMode themeMode, qreal radius = 4.0);",
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaControlStyle.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QWidget>",
            [[#include <QAbstractItemView>
#include <QCoreApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QPen>
#include <QStyleOption>
#include <QWidget>

namespace {
class BtSearcherKeyboardFocusTracker final : public QObject
{
public:
    explicit BtSearcherKeyboardFocusTracker(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

    bool active{false};

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (!event)
        {
            return false;
        }
        switch (event->type())
        {
        case QEvent::KeyPress:
        {
            const auto* keyEvent = static_cast<const QKeyEvent*>(event);
            switch (keyEvent->key())
            {
            case Qt::Key_Tab:
            case Qt::Key_Backtab:
            case Qt::Key_Up:
            case Qt::Key_Down:
            case Qt::Key_Left:
            case Qt::Key_Right:
            case Qt::Key_Home:
            case Qt::Key_End:
            case Qt::Key_PageUp:
            case Qt::Key_PageDown:
            case Qt::Key_Space:
            case Qt::Key_Return:
            case Qt::Key_Enter:
                if (!active)
                {
                    active = true;
                    if (QWidget* focused = QApplication::focusWidget())
                    {
                        if (auto* view = qobject_cast<QAbstractItemView*>(focused))
                        {
                            if (view->viewport())
                            {
                                view->viewport()->update();
                            }
                        }
                        focused->update();
                    }
                }
                break;
            default:
                break;
            }
            break;
        }
        case QEvent::FocusIn:
        {
            const auto* focusEvent = static_cast<const QFocusEvent*>(event);
            const Qt::FocusReason reason = focusEvent->reason();
            if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason)
            {
                active = true;
            }
            else if (reason == Qt::MouseFocusReason)
            {
                active = false;
            }
            break;
        }
        case QEvent::MouseButtonPress:
        {
            if (active)
            {
                active = false;
                if (QWidget* focused = QApplication::focusWidget())
                {
                    if (auto* view = qobject_cast<QAbstractItemView*>(focused))
                    {
                        if (view->viewport())
                        {
                            view->viewport()->update();
                        }
                    }
                    focused->update();
                }
            }
            break;
        }
        default:
            break;
        }
        return false;
    }
};

BtSearcherKeyboardFocusTracker* btsearcher_keyboardFocusTracker()
{
    static BtSearcherKeyboardFocusTracker* tracker = nullptr;
    if (!tracker)
    {
        if (QCoreApplication* app = QCoreApplication::instance())
        {
            tracker = new BtSearcherKeyboardFocusTracker(app);
            app->installEventFilter(tracker);
            QObject::connect(tracker, &QObject::destroyed, []() { tracker = nullptr; });
        }
    }
    return tracker;
}
} // namespace]],
            name)
        src = _replace_plain(src,
            [[QColor ElaControlStyle::getItemBackgroundColor(ElaThemeType::ThemeMode themeMode, QStyle::State state, bool isPressed, bool isAlternate)
{
    if (state.testFlag(QStyle::State_Selected))
    {
        return isPressed                              ? ElaThemeColor(themeMode, BasicHoverAlpha)
            : state.testFlag(QStyle::State_MouseOver) ? ElaThemeColor(themeMode, BasicPressAlpha)
                                                      : ElaThemeColor(themeMode, BasicHoverAlpha);
    }]],
            [[QColor ElaControlStyle::getItemBackgroundColor(ElaThemeType::ThemeMode themeMode, QStyle::State state, bool isPressed, bool isAlternate)
{
    if (state.testFlag(QStyle::State_Selected))
    {
        QColor accent = ElaThemeColor(themeMode, PrimaryNormal);
        const bool isDark = (themeMode == ElaThemeType::Dark);
        const bool strong = isPressed || state.testFlag(QStyle::State_MouseOver);
        accent.setAlpha(isDark ? (strong ? 62 : 48) : (strong ? 48 : 34));
        return accent;
    }]],
            name)
        src = _replace_plain(src,
            "    radius = qBound(0.0, radius, qMin(rect.width(), rect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(rect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = rect.adjusted(1, 1, -1, -1);",
            "    const QRectF frameRect = rect.adjusted(0.5, 0.5, -0.5, -0.5);\n    radius = qBound(0.0, radius, qMin(frameRect.width(), frameRect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(frameRect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = frameRect.adjusted(1, 1, -1, -1);",
            name)
        src = _replace_plain(src,
            "    const QColor stroke = ElaThemeColor(themeMode, BasicBorder);\n    QBrush borderBrush(stroke);\n    if (isEnabled)\n    {\n        // 输入框在明暗主题下都保留中性底线 与按钮的高光方向独立\n        QLinearGradient gradient(0, rect.bottom(), 0, rect.bottom() - 2);\n        gradient.setColorAt(0.5, ElaThemeColor(themeMode, BasicBorderDeep));\n        gradient.setColorAt(1, stroke);\n        borderBrush = gradient;\n    }",
            "    const QColor stroke = isEnabled ? (themeMode == ElaThemeType::Dark ? QColor(255, 255, 255, 104) : QColor(0, 0, 0, 112)) : ElaThemeColor(themeMode, BasicBorder);\n    QBrush borderBrush(stroke);",
            name)
        src = _replace_plain(src,
            [[        painter->drawRoundedRect(markRect, 1, 1);
    }
    painter->restore();
}]],
            [[        painter->drawRoundedRect(markRect, 1, 1);
    }
    painter->restore();
}

bool ElaControlStyle::isKeyboardFocusActive()
{
    auto* tracker = btsearcher_keyboardFocusTracker();
    return tracker ? tracker->active : false;
}

bool ElaControlStyle::shouldDrawKeyboardFocus(const QStyleOption* option, const QWidget* widget)
{
    const bool active = isKeyboardFocusActive();
    if (!option || !option->state.testFlag(QStyle::State_HasFocus))
    {
        return false;
    }
    if (widget && !widget->hasFocus())
    {
        return false;
    }
    return option->state.testFlag(QStyle::State_KeyboardFocusChange) || active;
}

void ElaControlStyle::drawItemFocusRect(QPainter* painter, const QRect& rect, ElaThemeType::ThemeMode themeMode, qreal radius)
{
    if (!painter || rect.width() < 6 || rect.height() < 6)
    {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(ElaThemeColor(themeMode, PrimaryNormal), 1.5));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(rect).adjusted(1.25, 1.25, -1.25, -1.25), radius, radius);
    painter->restore();
}]],
            name)
        return src
    end)

    -- 15. ElaCheckBoxStyle CJK right-edge clipping fix
    _patch_file(path.join(ela_dir, "Development", "ElaCheckBoxStyle.cpp"), function (src, name)
        return _replace_plain(src,
            "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget);",
            "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget).adjusted(0, 0, 8, 0);",
            name)
    end)

    -- 16. ElaColorAnimation immutable QHash key & O(1) lookup cache
    _patch_file(path.join(ela_dir, "Development", "ElaColorAnimation.h"), function (src, name)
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
    };]],
            name)
        src = _replace_plain(src,
            "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项",
            "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项\n        QPersistentModelIndex persistentIndex; // 仅用于清理失效条目 不参与哈希",
            name)
        src = _replace_plain(src,
            "    QColor _getColor(const ColorKey& key, const QColor& target, bool isImmediate);",
            "    QColor _getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate);",
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaColorAnimation.cpp"), function (src, name)
        src = _replace_plain(src,
            "    return _getAnimation(widget)->_getColor({role, QPersistentModelIndex(index), subject}, target, isImmediate);",
            "    // btsearcher_immutable_color_key\n    ColorKey key{role, index.isValid() ? index.row() : -1, index.isValid() ? index.column() : -1, index.isValid() ? index.internalId() : 0, index.isValid() ? index.model() : nullptr, subject};\n    return _getAnimation(widget)->_getColor(key, index, target, isImmediate);",
            name)
        src = _replace_plain(src,
            "        if ((color.isModelItem && !it.key().index.isValid()) || (it.key().subject && !color.subject))",
            "        if ((color.isModelItem && !color.persistentIndex.isValid()) || (it.key().subject && !color.subject))",
            name)
        src = _replace_plain(src,
            "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && index == other.index && subject == other.subject;\n}",
            "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && row == other.row && column == other.column && internalId == other.internalId && model == other.model && subject == other.subject;\n}",
            name)
        src = _replace_plain(src,
            "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QColor& target, bool isImmediate)",
            "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate)",
            name)
        src = _replace_plain(src,
            "        color.subject = key.subject;\n        color.isModelItem = key.index.isValid();",
            "        color.subject = key.subject;\n        color.persistentIndex = QPersistentModelIndex(rawIndex);\n        color.isModelItem = rawIndex.isValid();",
            name)
        src = _replace_plain(src,
            "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.key().index.isValid()) || (it.key().subject && !it.value().subject))",
            "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.value().persistentIndex.isValid()) || (it.key().subject && !it.value().subject))",
            name)
        src = _replace_plain(src,
            "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    auto* animation = widget->findChild<ElaColorAnimation*>(QString(), Qt::FindDirectChildrenOnly);\n    if (!animation)\n    {\n        animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    }\n    return animation;\n}",
            "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    // btsearcher_fast_anim_cache\n    static QHash<const QWidget*, ElaColorAnimation*> cache;\n    if (auto it = cache.constFind(widget); it != cache.constEnd()) {\n        return it.value();\n    }\n    auto* animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    cache.insert(widget, animation);\n    QObject::connect(animation, &QObject::destroyed, [widget]() { cache.remove(widget); });\n    return animation;\n}",
            name)
        return src
    end)

    -- 17. High-refresh-rate seamless smooth scrolling
    _write_if_changed(path.join(ela_dir, "Development", "ElaScrollAnimation.h"), [[#ifndef ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_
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
]])

    _write_if_changed(path.join(ela_dir, "Development", "ElaScrollAnimation.cpp"), [[#include "ElaScrollAnimation.h"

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
]])

    -- 18. ElaScrollBar Wayland wheel handling & rangeChanged guard
    _patch_file(path.join(ela_dir, "ElaScrollBar.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QWheelEvent>",
            "#include <QWheelEvent>\n#include <QInputDevice>",
            name)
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
    }]],
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "private", "ElaScrollBarPrivate.cpp"), function (src, name)
        return _replace_plain(src,
            "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    _scrollAnimation->stop();",
            "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    // btsearcher_preserve_scroll_anim\n    if (max <= min || q->value() > max || q->value() < min) { _scrollAnimation->stop(); }",
            name)
    end)

    -- 19. ElaTableView hover-row guard & ElaTreeView scrollbar range anim
    _patch_file(path.join(ela_dir, "ElaTableView.cpp"), function (src, name)
        return _replace_plain(src,
            "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        d->_tableViewStyle->setCurrentHoverRow(indexAt(event->pos()).row());\n        update();\n    }",
            "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        // btsearcher_hover_row_guard\n        const int row = indexAt(event->pos()).row();\n        if (d->_tableViewStyle->getCurrentHoverRow() != row) {\n            d->_tableViewStyle->setCurrentHoverRow(row);\n            viewport()->update();\n        }\n    }",
            name)
    end)

    _patch_file(path.join(ela_dir, "ElaTreeView.cpp"), function (src, name)
        src = _replace_plain(src,
            "    hScrollBar->setIsAnimation(true);",
            "    // btsearcher_tree_no_range_anim\n    hScrollBar->setIsAnimation(false);",
            name)
        src = _replace_plain(src,
            "    vScrollBar->setIsAnimation(true);",
            "    vScrollBar->setIsAnimation(false);",
            name)
        return src
    end)

    -- 20. Remove Windows YaHei-specific upward text shift in spin boxes
    for _, spin_file in ipairs({"ElaSpinBox.cpp", "ElaDoubleSpinBox.cpp"}) do
        _patch_file(path.join(ela_dir, spin_file), function (src, name)
            return _replace_plain(src, "padding-bottom:3px;", "padding-bottom:0px;", name)
        end)
    end

    -- 21. Keyboard accessibility for ElaNavigationBar / ElaNavigationView / footer ElaBaseListView
    _patch_file(path.join(ela_dir, "ElaNavigationBar.cpp"), function (src, name)
        return _replace_plain(src,
            "    d->_footerView->setItemDelegate(d->_footerDelegate);",
            [[    d->_footerView->setItemDelegate(d->_footerDelegate);
    d->_navigationView->setFocusPolicy(Qt::StrongFocus);
    d->_navigationView->setTabKeyNavigation(false);
    d->_footerView->setFocusPolicy(Qt::StrongFocus);
    d->_footerView->setTabKeyNavigation(false);
    QWidget::setTabOrder(d->_navigationView, d->_footerView);]],
            name)
    end)

    _patch_file(path.join(ela_dir, "private", "ElaNavigationBarPrivate.cpp"), function (src, name)
        return _replace_plain(src,
            [[        if (!view->selectionModel()->isSelected(index))
        {
            view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect);
        }]],
            [[        if (!view->selectionModel()->isSelected(index))
        {
            view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect);
        }
        view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);]],
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaNavigationView.h"), function (src, name)
        return _replace_plain(src,
            "    virtual void mouseReleaseEvent(QMouseEvent* event) override;",
            [[    virtual void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;]],
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaNavigationView.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QMouseEvent>",
            "#include <QFocusEvent>\n#include <QKeyEvent>\n#include <QMouseEvent>",
            name)
        src = _replace_plain(src,
            "    setSelectionMode(QAbstractItemView::NoSelection);",
            "    setSelectionMode(QAbstractItemView::NoSelection);\n    setFocusPolicy(Qt::StrongFocus);\n    setTabKeyNavigation(false);",
            name)
        src = _replace_plain(src,
            [[void ElaNavigationView::mouseReleaseEvent(QMouseEvent* event)
{
    QTreeView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton)
    {
        QModelIndex index = indexAt(event->pos());
        if (index.isValid() && (_expandAnimation->state() != QAbstractAnimation::Running || event->pos().y() < _expandTop))
        {
            Q_EMIT navigationClicked(index);
        }
        _navigationStyle->setPressIndex(QModelIndex());
    }
}]],
            [[void ElaNavigationView::mouseReleaseEvent(QMouseEvent* event)
{
    QTreeView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton)
    {
        QModelIndex index = indexAt(event->pos());
        if (index.isValid() && (_expandAnimation->state() != QAbstractAnimation::Running || event->pos().y() < _expandTop))
        {
            Q_EMIT navigationClicked(index);
        }
        _navigationStyle->setPressIndex(QModelIndex());
    }
}

void ElaNavigationView::focusInEvent(QFocusEvent* event)
{
    QTreeView::focusInEvent(event);
    if (!currentIndex().isValid() && model() && model()->rowCount() > 0)
    {
        QModelIndex target;
        if (auto* navModel = qobject_cast<ElaNavigationModel*>(model()))
        {
            ElaNavigationNode* selected = navModel->getSelectedExpandedNode() ? navModel->getSelectedExpandedNode() : navModel->getSelectedNode();
            if (selected)
            {
                target = selected->getModelIndex();
            }
        }
        if (!target.isValid())
        {
            for (int row = 0; row < model()->rowCount(); ++row)
            {
                QModelIndex candidate = model()->index(row, 0);
                auto* node = static_cast<ElaNavigationNode*>(candidate.internalPointer());
                if (node && !node->getIsCategoryNode() && !isRowHidden(row, QModelIndex()))
                {
                    target = candidate;
                    break;
                }
            }
        }
        if (target.isValid())
        {
            setCurrentIndex(target);
        }
    }
    viewport()->update();
}

void ElaNavigationView::focusOutEvent(QFocusEvent* event)
{
    QTreeView::focusOutEvent(event);
    viewport()->update();
}

void ElaNavigationView::keyPressEvent(QKeyEvent* event)
{
    const int key = event->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)
    {
        QModelIndex idx = currentIndex();
        if (!idx.isValid() && model() && model()->rowCount() > 0)
        {
            idx = model()->index(0, 0);
            setCurrentIndex(idx);
        }
        if (idx.isValid())
        {
            Q_EMIT navigationClicked(idx);
            viewport()->update();
            event->accept();
            return;
        }
    }
    if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Home || key == Qt::Key_End)
    {
        if (model() && model()->rowCount() > 0)
        {
            auto isNavigable = [this](const QModelIndex& idx) -> bool {
                if (!idx.isValid())
                {
                    return false;
                }
                auto* node = static_cast<ElaNavigationNode*>(idx.internalPointer());
                return node && !node->getIsCategoryNode() && !isRowHidden(idx.row(), idx.parent());
            };
            QModelIndex cur = currentIndex();
            QModelIndex next;
            if (key == Qt::Key_Home)
            {
                next = model()->index(0, 0);
                while (next.isValid() && !isNavigable(next))
                {
                    next = indexBelow(next);
                }
            }
            else if (key == Qt::Key_End)
            {
                next = model()->index(model()->rowCount() - 1, 0);
                while (indexBelow(next).isValid())
                {
                    next = indexBelow(next);
                }
                while (next.isValid() && !isNavigable(next))
                {
                    next = indexAbove(next);
                }
            }
            else if (key == Qt::Key_Down)
            {
                next = cur.isValid() ? indexBelow(cur) : model()->index(0, 0);
                while (next.isValid() && !isNavigable(next))
                {
                    next = indexBelow(next);
                }
            }
            else if (key == Qt::Key_Up)
            {
                next = cur.isValid() ? indexAbove(cur) : model()->index(0, 0);
                while (next.isValid() && !isNavigable(next))
                {
                    next = indexAbove(next);
                }
            }
            if (next.isValid())
            {
                setCurrentIndex(next);
                scrollTo(next);
            }
            viewport()->update();
            event->accept();
            return;
        }
    }
    if (key == Qt::Key_Right || key == Qt::Key_Left)
    {
        QModelIndex idx = currentIndex();
        if (idx.isValid())
        {
            auto* node = static_cast<ElaNavigationNode*>(idx.internalPointer());
            if (node && node->getIsExpanderNode())
            {
                const bool wantExpand = (key == Qt::Key_Right);
                if (isExpanded(idx) != wantExpand)
                {
                    Q_EMIT navigationClicked(idx);
                    viewport()->update();
                }
                event->accept();
                return;
            }
        }
    }
    QTreeView::keyPressEvent(event);
    viewport()->update();
}]],
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaNavigationStyle.cpp"), function (src, name)
        return _replace_plain(src,
            [[            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, vopt->state, index == _pPressIndex);
            painter->fillPath(path, ElaColorAnimation::getColor(widget, background, "ItemBackground", vopt->index));
            painter->restore();]],
            [[            const bool isCurrentFocused = _navigationView && _navigationView->hasFocus() && (vopt->index == _navigationView->currentIndex());
            const bool showKeyboardFocus = isCurrentFocused && (vopt->state.testFlag(QStyle::State_KeyboardFocusChange) || ElaControlStyle::isKeyboardFocusActive());
            QStyle::State itemState = vopt->state;
            if (showKeyboardFocus)
            {
                itemState |= QStyle::State_MouseOver;
            }
            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState, index == _pPressIndex);
            painter->fillPath(path, ElaColorAnimation::getColor(widget, background, "ItemBackground", vopt->index));
            if (showKeyboardFocus)
            {
                ElaControlStyle::drawItemFocusRect(painter, itemRect, _themeMode, 5.0);
            }
            painter->restore();]],
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaBaseListView.h"), function (src, name)
        return _replace_plain(src,
            "    virtual void mouseDoubleClickEvent(QMouseEvent* event) override;",
            [[    virtual void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;]],
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaBaseListView.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QMouseEvent>",
            "#include <QFocusEvent>\n#include <QKeyEvent>\n#include <QMouseEvent>",
            name)
        src = _replace_plain(src,
            [[void ElaBaseListView::mouseDoubleClickEvent(QMouseEvent* event)
{
    Q_EMIT mouseDoubleClick(indexAt(event->pos()));
    QListView::mouseDoubleClickEvent(event);
}]],
            [[void ElaBaseListView::mouseDoubleClickEvent(QMouseEvent* event)
{
    Q_EMIT mouseDoubleClick(indexAt(event->pos()));
    QListView::mouseDoubleClickEvent(event);
}

void ElaBaseListView::focusInEvent(QFocusEvent* event)
{
    QListView::focusInEvent(event);
    if (!currentIndex().isValid() && model() && model()->rowCount() > 0)
    {
        setCurrentIndex(model()->index(0, 0));
    }
    viewport()->update();
}

void ElaBaseListView::focusOutEvent(QFocusEvent* event)
{
    QListView::focusOutEvent(event);
    viewport()->update();
}

void ElaBaseListView::keyPressEvent(QKeyEvent* event)
{
    const int key = event->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)
    {
        QModelIndex idx = currentIndex();
        if (!idx.isValid() && model() && model()->rowCount() > 0)
        {
            idx = model()->index(0, 0);
            setCurrentIndex(idx);
        }
        if (idx.isValid())
        {
            Q_EMIT clicked(idx);
            viewport()->update();
            event->accept();
            return;
        }
    }
    if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Home || key == Qt::Key_End)
    {
        const int rows = model() ? model()->rowCount() : 0;
        if (rows > 0)
        {
            int row = currentIndex().isValid() ? currentIndex().row() : 0;
            if (key == Qt::Key_Home)
            {
                row = 0;
            }
            else if (key == Qt::Key_End)
            {
                row = rows - 1;
            }
            else if (key == Qt::Key_Down)
            {
                row = qMin(rows - 1, currentIndex().isValid() ? row + 1 : 0);
            }
            else if (key == Qt::Key_Up)
            {
                row = qMax(0, currentIndex().isValid() ? row - 1 : rows - 1);
            }
            const QModelIndex next = model()->index(row, 0);
            if (next.isValid())
            {
                setCurrentIndex(next);
                scrollTo(next);
            }
            viewport()->update();
            event->accept();
            return;
        }
    }
    QListView::keyPressEvent(event);
    viewport()->update();
}]],
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaFooterDelegate.cpp"), function (src, name)
        src = _replace_plain(src,
            "#include <QPainter>",
            "#include <QAbstractItemView>\n#include <QPainter>",
            name)
        src = _replace_plain(src,
            [[    const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, option.state, index == _pPressIndex);
    painter->fillPath(path, ElaColorAnimation::getColor(option.widget, background, "ItemBackground", index));
    painter->restore();]],
            [[    const auto* view = qobject_cast<const QAbstractItemView*>(option.widget);
    const bool isCurrentFocused = view && view->hasFocus() && (index == view->currentIndex());
    const bool showKeyboardFocus = isCurrentFocused && (option.state.testFlag(QStyle::State_KeyboardFocusChange) || ElaControlStyle::isKeyboardFocusActive());
    QStyle::State itemState = option.state;
    if (showKeyboardFocus)
    {
        itemState |= QStyle::State_MouseOver;
    }
    const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState, index == _pPressIndex);
    painter->fillPath(path, ElaColorAnimation::getColor(option.widget, background, "ItemBackground", index));
    if (showKeyboardFocus)
    {
        ElaControlStyle::drawItemFocusRect(painter, itemRect, _themeMode, 8.0);
    }
    painter->restore();]],
            name)
        return src
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaNavigationModel.cpp"), function (src, name)
        return _replace_plain(src,
            [[QVariant ElaNavigationModel::data(const QModelIndex& index, int role) const
{
    Q_UNUSED(index)
    Q_UNUSED(role)
    return QVariant();
}]],
            [[QVariant ElaNavigationModel::data(const QModelIndex& index, int role) const
{
    if (index.isValid() && role == Qt::AccessibleTextRole)
    {
        if (auto* node = static_cast<ElaNavigationNode*>(index.internalPointer()))
        {
            return node->getNodeTitle();
        }
    }
    return QVariant();
}]],
            name)
    end)

    _patch_file(path.join(ela_dir, "Development", "ElaFooterModel.cpp"), function (src, name)
        return _replace_plain(src,
            [[QVariant ElaFooterModel::data(const QModelIndex& index, int role) const
{
    if (index.isValid() && index.row() >= 0 && role == Qt::UserRole)
    {
        if (index.row() < _footerNodeList.count())
        {
            return QVariant::fromValue(_footerNodeList[index.row()]);
        }
    }
    return QVariant();
}]],
            [[QVariant ElaFooterModel::data(const QModelIndex& index, int role) const
{
    if (index.isValid() && index.row() >= 0 && index.row() < _footerNodeList.count())
    {
        if (role == Qt::UserRole)
        {
            return QVariant::fromValue(_footerNodeList[index.row()]);
        }
        if (role == Qt::AccessibleTextRole)
        {
            return _footerNodeList[index.row()]->getNodeTitle();
        }
    }
    return QVariant();
}]],
            name)
    end)
end

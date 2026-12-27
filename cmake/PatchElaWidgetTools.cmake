# SPDX-License-Identifier: AGPL-3.0-or-later

if(NOT DEFINED ELA_SRC_DIR)
    message(FATAL_ERROR "ELA_SRC_DIR is required")
endif()

file(GLOB_RECURSE _ela_cpp_files "${ELA_SRC_DIR}/ElaWidgetTools/*.cpp")

foreach(_file IN LISTS _ela_cpp_files)
    file(READ "${_file}" _content)
    set(_orig "${_content}")

    string(REGEX REPLACE
        "QChar\\((ElaIconType::[A-Za-z0-9_]+|awesome|icon|d->_pAwesome|d->_pElaIcon|node->getAwesome\\(\\)|suggest->getElaIcon\\(\\))\\)"
        "QChar(static_cast<ushort>(\\1))"
        _content "${_content}")

    string(REPLACE
        "QChar(_pIsPinned ? ElaIconType::Thumbtack : ElaIconType::Xmark)"
        "QChar(static_cast<ushort>(_pIsPinned ? ElaIconType::Thumbtack : ElaIconType::Xmark))"
        _content "${_content}")

    if(NOT _content STREQUAL _orig)
        file(WRITE "${_file}" "${_content}")
    endif()
endforeach()

set(_appbar_priv_h "${ELA_SRC_DIR}/ElaWidgetTools/private/ElaAppBarPrivate.h")
if(EXISTS "${_appbar_priv_h}")
    file(READ "${_appbar_priv_h}" _hdr)
    if(NOT _hdr MATCHES "#include <QPoint>")
        string(REPLACE "#include \"ElaPropertyMacro.h\"" "#include \"ElaPropertyMacro.h\"\n#include <QPoint>" _hdr "${_hdr}")
        file(WRITE "${_appbar_priv_h}" "${_hdr}")
    endif()
endif()

set(_theme_priv_cpp "${ELA_SRC_DIR}/ElaWidgetTools/private/ElaThemePrivate.cpp")
if(EXISTS "${_theme_priv_cpp}")
    file(READ "${_theme_priv_cpp}" _src)
    if(NOT _src MATCHES "#include <QIODevice>")
        string(REPLACE "#include \"ElaThemePrivate.h\"" "#include \"ElaThemePrivate.h\"\n#include <QIODevice>" _src "${_src}")
        file(WRITE "${_theme_priv_cpp}" "${_src}")
    endif()
endif()

# High-DPI crisp ElaIcon rendering (3x supersampling with grayscale antialiasing)
set(_ela_icon_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaIcon.cpp")
if(EXISTS "${_ela_icon_cpp}")
    set(_new_ela_icon
"#include \"ElaIcon.h\"

#include \"ElaApplication.h\"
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
    QFont iconFont(QStringLiteral(\"ElaAwesome\"));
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
")
    file(READ "${_ela_icon_cpp}" _cur_icon)
    if(NOT _cur_icon STREQUAL _new_ela_icon)
        file(WRITE "${_ela_icon_cpp}" "${_new_ela_icon}")
    endif()
endif()

# Disable RGB subpixel color fringing on ElaAwesome icon fonts in ElaIconButton, ElaToolButtonStyle, ElaMenuStyle
set(_icon_btn_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaIconButton.cpp")
if(EXISTS "${_icon_btn_cpp}")
    file(READ "${_icon_btn_cpp}" _src)
    if(NOT _src MATCHES "NoSubpixelAntialias")
        string(REPLACE
            "iconFont.setPixelSize(pixelSize);"
            "iconFont.setPixelSize(pixelSize);\n    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);"
            _src "${_src}")
        file(WRITE "${_icon_btn_cpp}" "${_src}")
    endif()
endif()

set(_tool_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaToolButtonStyle.cpp")
if(EXISTS "${_tool_style_cpp}")
    file(READ "${_tool_style_cpp}" _src)
    if(NOT _src MATCHES "NoSubpixelAntialias")
        string(REPLACE
            "QFont iconFont = QFont(\"ElaAwesome\");"
            "QFont iconFont = QFont(\"ElaAwesome\");\n            iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);"
            _src "${_src}")
        file(WRITE "${_tool_style_cpp}" "${_src}")
    endif()
endif()

# Fix ElaComboBoxPopup for Wayland & opaque rendering (remove broken QSS wrapper, zero Wayland outer margins to avoid double border, auto-fit width, never blank combo on Wayland)
set(_combo_popup_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaComboBoxPopup.cpp")
if(EXISTS "${_combo_popup_cpp}")
    file(READ "${_combo_popup_cpp}" _src)
    if(_src MATCHES "btsearcher_elaComboIsWayland")
        string(REPLACE
            "return btsearcher_elaComboIsWayland() ? QMargins(0, 4, 0, 4) : eTheme->getShadowMargins();"
            "return btsearcher_elaComboIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();"
            _src "${_src}")
        string(REPLACE
            "    layout->setContentsMargins(btsearcher_elaComboMargins());"
            "    layout->setContentsMargins(btsearcher_elaComboIsWayland() ? QMargins(1, 3, 1, 3) : btsearcher_elaComboMargins());"
            _src "${_src}")
        if(NOT _src MATCHES "btsearcher_comboInnerPad")
            string(REPLACE
                "    int popupHeight = margins.top() + margins.bottom();"
                "    const int btsearcher_comboInnerPad = btsearcher_elaComboIsWayland() ? 3 : 0;\n    int popupHeight = margins.top() + margins.bottom() + btsearcher_comboInnerPad * 2;"
                _src "${_src}")
            string(REPLACE
                "    view->setGeometry(_fullBodyRect);"
                "    view->setGeometry(_fullBodyRect.adjusted(btsearcher_elaComboIsWayland() ? 1 : 0, btsearcher_comboInnerPad, btsearcher_elaComboIsWayland() ? -1 : 0, -btsearcher_comboInnerPad));"
                _src "${_src}")
        endif()
        file(WRITE "${_combo_popup_cpp}" "${_src}")
    else()
        # Undo legacy broken stylesheet/NoFrame patch if present from a prior build
        string(REPLACE
            "container->setObjectName(\"ElaComboBoxContainer\");\n        container->setAutoFillBackground(false);\n        container->setStyleSheet(\"#ElaComboBoxContainer{background:transparent;border:none;}\");\n        if (auto* f = qobject_cast<QFrame*>(container)) { f->setFrameShape(QFrame::NoFrame); }"
            "container->setObjectName(\"ElaComboBoxContainer\");"
            _src "${_src}")
        string(REPLACE
            "        container->setAutoFillBackground(false);\n        if (auto* f = qobject_cast<QFrame*>(container)) { f->setFrameShape(QFrame::NoFrame); }\n        QPalette cp = container->palette(); cp.setColor(QPalette::Window, Qt::transparent); container->setPalette(cp);"
            ""
            _src "${_src}")

        string(REPLACE
            "#include <QWindow>"
            "#include <QWindow>\n#include <QFontMetrics>\n#include <QGuiApplication>\n\nnamespace {\nbool btsearcher_elaComboIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral(\"wayland\"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaComboMargins() {\n    return btsearcher_elaComboIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}"
            _src "${_src}")

        string(REPLACE
            "container->setObjectName(\"ElaComboBoxContainer\");"
            "container->setObjectName(\"ElaComboBoxContainer\");\n        container->setAutoFillBackground(false);\n        container->setStyleSheet(QString());"
            _src "${_src}")

        string(REPLACE
            "layout->setContentsMargins(eTheme->getShadowMargins());"
            "layout->setContentsMargins(btsearcher_elaComboIsWayland() ? QMargins(1, 3, 1, 3) : btsearcher_elaComboMargins());"
            _src "${_src}")

        string(REPLACE
            "_isDropDown = isDropDown || _comboBox->isEditable();"
            "_isDropDown = isDropDown || _comboBox->isEditable() || btsearcher_elaComboIsWayland();"
            _src "${_src}")

        string(REPLACE
            "const QMargins margins = eTheme->getShadowMargins();"
            "const QMargins margins = btsearcher_elaComboMargins();"
            _src "${_src}")

        string(REPLACE
            "    int popupHeight = margins.top() + margins.bottom();"
            "    const int btsearcher_comboInnerPad = btsearcher_elaComboIsWayland() ? 3 : 0;\n    int popupHeight = margins.top() + margins.bottom() + btsearcher_comboInnerPad * 2;"
            _src "${_src}")

        string(REPLACE
            "    view->setGeometry(_fullBodyRect);"
            "    view->setGeometry(_fullBodyRect.adjusted(btsearcher_elaComboIsWayland() ? 1 : 0, btsearcher_comboInnerPad, btsearcher_elaComboIsWayland() ? -1 : 0, -btsearcher_comboInnerPad));"
            _src "${_src}")

        string(REPLACE
            "const int popupWidth = qMin(_comboBox->width() + margins.left() + margins.right(), availableRect.width());"
            "int desiredBodyWidth = _comboBox->width();\n    const QFontMetrics itemFm(view->font());\n    for (int row = 0; row < _comboBox->count(); ++row) {\n        desiredBodyWidth = qMax(desiredBodyWidth, itemFm.horizontalAdvance(_comboBox->itemText(row)) + 44);\n    }\n    desiredBodyWidth = qMin(desiredBodyWidth, qMax(_comboBox->width(), 340));\n    const int popupWidth = qMin(desiredBodyWidth + margins.left() + margins.right(), availableRect.width());"
            _src "${_src}")

        string(REPLACE
            "_container->move(popupX, popupY);"
            "if (!btsearcher_elaComboIsWayland()) { _container->move(popupX, popupY); }"
            _src "${_src}")

        string(REPLACE
            "if (!ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))"
            "if (btsearcher_elaComboIsWayland() || !ElaColorAnimation::getIsAnimationEnabled(_comboBox) || !QApplication::isEffectEnabled(Qt::UI_AnimateCombo))"
            _src "${_src}")

        string(REPLACE
            "_fullBodyRect = _container->rect().marginsRemoved(eTheme->getShadowMargins());"
            "_fullBodyRect = _container->rect().marginsRemoved(btsearcher_elaComboMargins());"
            _src "${_src}")

        file(WRITE "${_combo_popup_cpp}" "${_src}")
    endif()
endif()

# Fix ElaComboBoxStyle: opaque popup backdrop, zero Wayland outer margins (no double border), fix left blue pill overlapping first character
set(_combo_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaComboBoxStyle.cpp")
if(EXISTS "${_combo_style_cpp}")
    file(READ "${_combo_style_cpp}" _src)
    if(NOT _src MATCHES "case QStyle::PE_Frame:")
        string(REPLACE
            "    case QStyle::PE_Widget:\n    case QStyle::PE_PanelLineEdit:"
            "    case QStyle::PE_Widget:\n    case QStyle::PE_Frame:\n    case QStyle::PE_FrameMenu:\n    case QStyle::PE_PanelLineEdit:"
            _src "${_src}")
    endif()
    if(_src MATCHES "btsearcher_comboStyleIsWayland")
        string(REPLACE
            "const QMargins margins = isWayland ? QMargins(0, 4, 0, 4) : eTheme->getShadowMargins();"
            "const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();"
            _src "${_src}")
        file(WRITE "${_combo_style_cpp}" "${_src}")
    else()
        string(REPLACE
            "#include <QStyleOption>"
            "#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_comboStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral(\"wayland\"), Qt::CaseInsensitive);\n}\n}"
            _src "${_src}")
        string(REPLACE
            "const QMargins margins = eTheme->getShadowMargins();"
            "const bool isWayland = btsearcher_comboStyleIsWayland();\n            const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();"
            _src "${_src}")
        string(REPLACE
            "if (shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }"
            "if (!isWayland && shadowOpacity > 0.005)\n            {\n                eTheme->drawEffectShadow(painter, shadowRect, margins, borderRadius, shadowOpacity);\n            }"
            _src "${_src}")
        string(REPLACE
            "painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), 1));\n            painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase)));"
            "const QColor popupBorder = _themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder);\n            QColor popupFill = ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, PopupBase));\n            popupFill.setAlpha(255);\n            painter->setPen(QPen(popupBorder, 1));\n            painter->setBrush(popupFill);"
            _src "${_src}")
        string(REPLACE
            "            int margin = 2;\n            painter->save();\n            const qreal baseOpacity = painter->opacity();\n            painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);\n            painter->setOpacity(baseOpacity * popupOpacity * chromeOpacity);\n            painter->setPen(Qt::NoPen);\n            QPainterPath path;\n            QRect optionRect = option->rect;\n            optionRect.adjust(margin, margin, -margin, -margin);\n#ifndef Q_OS_WIN\n            optionRect.adjust(6, 0, -6, 0);\n#endif\n            path.addRoundedRect(optionRect, 5, 5);\n            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState);\n            painter->setBrush(ElaColorAnimation::getColor(widget, background, \"ItemBackground\", vopt->index));\n            painter->drawPath(path);\n            if (itemState.testFlag(QStyle::State_Selected))\n            {\n                painter->setBrush(ElaThemeColor(_themeMode, PrimaryNormal));\n                painter->drawRoundedRect(QRectF(optionRect.x() + 3, optionRect.y() + optionRect.height() * 0.2, 3, optionRect.height() * 0.6), 1.5, 1.5);\n            }\n            // 文字绘制\n            painter->setOpacity(baseOpacity * popupOpacity);\n            painter->setPen(option->state.testFlag(QStyle::State_Enabled) ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));\n            QRect textRect = visualRect(vopt->direction, option->rect, option->rect.adjusted(12, 0, -12, 0));"
            "            painter->save();\n            const qreal baseOpacity = painter->opacity();\n            painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);\n            painter->setOpacity(baseOpacity * popupOpacity * chromeOpacity);\n            painter->setPen(Qt::NoPen);\n            QPainterPath path;\n            QRect optionRect = option->rect.adjusted(4, 2, -4, -2);\n            path.addRoundedRect(optionRect, 5, 5);\n            const QColor background = ElaControlStyle::getItemBackgroundColor(_themeMode, itemState);\n            painter->setBrush(ElaColorAnimation::getColor(widget, background, \"ItemBackground\", vopt->index));\n            painter->drawPath(path);\n            if (itemState.testFlag(QStyle::State_Selected))\n            {\n                painter->setBrush(ElaThemeColor(_themeMode, PrimaryNormal));\n                painter->drawRoundedRect(QRectF(optionRect.x() + 4, optionRect.y() + optionRect.height() * 0.22, 3, optionRect.height() * 0.56), 1.5, 1.5);\n            }\n            // 文字绘制\n            painter->setOpacity(baseOpacity * popupOpacity);\n            painter->setPen(option->state.testFlag(QStyle::State_Enabled) ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));\n            QRect textRect = visualRect(vopt->direction, option->rect, optionRect.adjusted(14, 0, -10, 0));"
            _src "${_src}")
        file(WRITE "${_combo_style_cpp}" "${_src}")
    endif()
endif()

# Fix ElaMenu / ElaMenuStyle zero outer margins on Wayland (no double border) and grayscale icons
set(_menu_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaMenu.cpp")
if(EXISTS "${_menu_cpp}")
    file(READ "${_menu_cpp}" _src)
    if(_src MATCHES "btsearcher_elaMenuMargins")
        string(REPLACE
            "return btsearcher_elaMenuIsWayland() ? QMargins(2, 4, 2, 4) : eTheme->getShadowMargins();"
            "return btsearcher_elaMenuIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();"
            _src "${_src}")
        file(WRITE "${_menu_cpp}" "${_src}")
    else()
        string(REPLACE
            "#include <QScreen>"
            "#include <QScreen>\nnamespace {\nbool btsearcher_elaMenuIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral(\"wayland\"), Qt::CaseInsensitive);\n}\nQMargins btsearcher_elaMenuMargins() {\n    return btsearcher_elaMenuIsWayland() ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n}\n}"
            _src "${_src}")
        string(REPLACE
            "setContentsMargins(eTheme->getShadowMargins());"
            "setContentsMargins(btsearcher_elaMenuMargins());"
            _src "${_src}")
        string(REPLACE
            "const QMargins margins = eTheme->getShadowMargins();"
            "const QMargins margins = btsearcher_elaMenuMargins();"
            _src "${_src}")
        string(REPLACE
            "    move(position);\n    updateGeometry();"
            "    if (!btsearcher_elaMenuIsWayland()) { move(position); }\n    updateGeometry();"
            _src "${_src}")
        string(REPLACE
            "    d->_startShowAnimation(isSlideDown, bodyHeight);"
            "    if (!btsearcher_elaMenuIsWayland()) { d->_startShowAnimation(isSlideDown, bodyHeight); }"
            _src "${_src}")
        file(WRITE "${_menu_cpp}" "${_src}")
    endif()
endif()

set(_menu_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaMenuStyle.cpp")
if(EXISTS "${_menu_style_cpp}")
    file(READ "${_menu_style_cpp}" _src)
    if(_src MATCHES "btsearcher_elaMenuStyleIsWayland")
        string(REPLACE
            "const QMargins margins = isWayland ? QMargins(2, 4, 2, 4) : eTheme->getShadowMargins();"
            "const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();"
            _src "${_src}")
        file(WRITE "${_menu_style_cpp}" "${_src}")
    else()
        string(REPLACE
            "#include <QStyleOption>"
            "#include <QStyleOption>\n#include <QGuiApplication>\nnamespace {\nbool btsearcher_elaMenuStyleIsWayland() {\n    return QGuiApplication::platformName().startsWith(QStringLiteral(\"wayland\"), Qt::CaseInsensitive);\n}\n}"
            _src "${_src}")
        string(REPLACE
            "        const QMargins margins = eTheme->getShadowMargins();\n        eTheme->drawEffectShadow(painter, option->rect, margins, 6);\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBorder));"
            "        const bool isWayland = btsearcher_elaMenuStyleIsWayland();\n        const QMargins margins = isWayland ? QMargins(0, 0, 0, 0) : eTheme->getShadowMargins();\n        if (!isWayland) { eTheme->drawEffectShadow(painter, option->rect, margins, 6); }\n        // 背景绘制\n        const QRect foregroundRect = option->rect.marginsRemoved(margins);\n        painter->setPen(_themeMode == ElaThemeType::Dark ? QColor(74, 74, 80) : ElaThemeColor(_themeMode, BasicBorder));"
            _src "${_src}")
        string(REPLACE
            "QFont iconFont(\"ElaAwesome\");"
            "QFont iconFont(\"ElaAwesome\");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);"
            _src "${_src}")
        string(REPLACE
            "QFont iconFont = QFont(\"ElaAwesome\");"
            "QFont iconFont = QFont(\"ElaAwesome\");\n                    iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);"
            _src "${_src}")
        file(WRITE "${_menu_style_cpp}" "${_src}")
    endif()
endif()

# Fix ElaDialog border visibility on Linux/Wayland frameless windows
set(_ela_dialog_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaDialog.cpp")
if(EXISTS "${_ela_dialog_cpp}")
    file(READ "${_ela_dialog_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_dialogBorder")
        string(REPLACE
            "        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), \"Background\"));\n        painter.drawRect(rect());"
            "        const QColor btsearcher_dialogBorder = d->_themeMode == ElaThemeType::Dark ? QColor(76, 76, 82) : QColor(206, 210, 218);\n        painter.setPen(Qt::NoPen);\n        painter.setBrush(ElaColorAnimation::getColor(this, ElaThemeColor(d->_themeMode, PopupBase), \"Background\"));\n        painter.drawRect(rect());\n        painter.setPen(QPen(btsearcher_dialogBorder, 1));\n        painter.setBrush(Qt::NoBrush);\n        painter.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));"
            _src "${_src}")
        file(WRITE "${_ela_dialog_cpp}" "${_src}")
    endif()
endif()

# Fix ElaAppBar on Linux: prevent resize border from hijacking close/min/max button clicks, slightly taller 36px bar with crisp 44px buttons
set(_ela_appbar_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaAppBar.cpp")
if(EXISTS "${_ela_appbar_cpp}")
    file(READ "${_ela_appbar_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_appbar_hover_guard")
        string(REPLACE
            "d->_pAppBarHeight = ElaWidgetToolsSize::DefaultControlHeight;"
            "d->_pAppBarHeight = 36;"
            _src "${_src}")
        string(REPLACE
            "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 18, 40, d->_pAppBarHeight, this);"
            "d->_closeButton = new ElaIconButton(ElaIconType::Xmark, 15, 44, d->_pAppBarHeight, this);"
            _src "${_src}")
        string(REPLACE
            "    d->_minButton->setFixedSize(40, d->_pAppBarHeight);"
            "    d->_minButton->setFixedSize(42, d->_pAppBarHeight);"
            _src "${_src}")
        string(REPLACE
            "    d->_maxButton->setFixedSize(40, d->_pAppBarHeight);"
            "    d->_maxButton->setFixedSize(42, d->_pAppBarHeight);"
            _src "${_src}")
        string(REPLACE
            "    d->_themeChangeButton->setFixedSize(40, d->_pAppBarHeight);"
            "    d->_themeChangeButton->setFixedSize(42, d->_pAppBarHeight);"
            _src "${_src}")
        string(REPLACE
            "        if (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins))"
            "        bool btsearcher_appbar_hover_guard = false;\n        if (p.y() >= 0 && p.y() < height()) {\n            const QPoint barPos = mapFrom(window(), p);\n            for (QWidget* clientBtn : d->_clientWidgetList) {\n                if (clientBtn && clientBtn->isVisible() && clientBtn->geometry().contains(barPos)) {\n                    btsearcher_appbar_hover_guard = true;\n                    break;\n                }\n            }\n        }\n        if (btsearcher_appbar_hover_guard || (p.x() >= d->_margins && p.x() <= (window()->width() - d->_margins) && p.y() >= d->_margins && p.y() <= (window()->height() - d->_margins)))"
            _src "${_src}")
        file(WRITE "${_ela_appbar_cpp}" "${_src}")
    endif()
endif()

# Center icon/title vertically in 36px ElaAppBar
set(_ela_appbar_priv_cpp "${ELA_SRC_DIR}/ElaWidgetTools/private/ElaAppBarPrivate.cpp")
if(EXISTS "${_ela_appbar_priv_cpp}")
    file(READ "${_ela_appbar_priv_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_appbar_center")
        string(REPLACE
            "    if (widget == _iconLabel || widget == _titleLabel)\n    {\n        vLayout->addSpacing(6);\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();"
            "    const bool btsearcher_appbar_center = (widget == _iconLabel || widget == _titleLabel);\n    if (btsearcher_appbar_center)\n    {\n        vLayout->addStretch();\n    }\n    vLayout->addWidget(widget);\n    vLayout->addStretch();"
            _src "${_src}")
        file(WRITE "${_ela_appbar_priv_cpp}" "${_src}")
    endif()
endif()

# Fix ElaMessageBar hardcoded Windows font on Linux
set(_msg_bar_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaMessageBar.cpp")
if(EXISTS "${_msg_bar_cpp}")
    file(READ "${_msg_bar_cpp}" _src)
    if(_src MATCHES "微软雅黑")
        string(REPLACE "setFont(QFont(\"微软雅黑\"));" "setFont(QApplication::font());" _src "${_src}")
        file(WRITE "${_msg_bar_cpp}" "${_src}")
    endif()
endif()

# Upgrade ElaTableViewStyle: work with any QTableView/QTableWidget, suppress Fusion focus rect, honor Qt::ForegroundRole, crisp header hairline
set(_table_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaTableViewStyle.cpp")
if(EXISTS "${_table_style_cpp}")
    file(READ "${_table_style_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_table_style_v2")
        string(REPLACE
            "#include <QStyleOptionViewItem>"
            "#include <QStyleOptionViewItem>\n#include <QTableView>"
            _src "${_src}")
        string(REPLACE
            "const ElaTableView* tabView = dynamic_cast<const ElaTableView*>(widget);"
            "const QTableView* tabView = qobject_cast<const QTableView*>(widget); // btsearcher_table_style_v2"
            _src "${_src}")
        string(REPLACE
            "    case QStyle::PE_Widget:\n    {\n        return;\n    }"
            "    case QStyle::PE_Widget:\n    case QStyle::PE_FrameFocusRect:\n    {\n        return;\n    }"
            _src "${_src}")
        string(REPLACE
            "painter->drawRoundedRect(frameRect, 3, 3);"
            "painter->drawRoundedRect(frameRect, 6, 6);"
            _src "${_src}")
        string(REPLACE
            "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->restore();"
            "        painter->setBrush(ElaColorAnimation::getColor(widget, background, role));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();"
            _src "${_src}")
        string(REPLACE
            "        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), \"HeaderEmptyBackground\"));\n        painter->drawRect(frameRect);\n        painter->restore();"
            "        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), \"HeaderEmptyBackground\"));\n        painter->drawRect(frameRect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(frameRect.bottomLeft(), frameRect.bottomRight());\n        painter->restore();"
            _src "${_src}")
        string(REPLACE
            "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(ElaThemeColor(_themeMode, BasicText));"
            "            if (!vopt->text.isEmpty())\n            {\n                QColor fgColor = ElaThemeColor(_themeMode, BasicText);\n                const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                if (fgVar.canConvert<QBrush>()) {\n                    const QColor c = fgVar.value<QBrush>().color();\n                    if (c.isValid()) fgColor = c;\n                } else if (fgVar.canConvert<QColor>()) {\n                    const QColor c = fgVar.value<QColor>();\n                    if (c.isValid()) fgColor = c;\n                }\n                painter->setPen(fgColor);"
            _src "${_src}")
        file(WRITE "${_table_style_cpp}" "${_src}")
    endif()
endif()

# Upgrade ElaTreeViewStyle: suppress focus rect, honor Qt::ForegroundRole, elide single-line text, crisp header hairline
set(_tree_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaTreeViewStyle.cpp")
if(EXISTS "${_tree_style_cpp}")
    file(READ "${_tree_style_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_tree_style_v2")
        string(REPLACE
            "    case QStyle::PE_Frame:\n    {\n        return;\n    }"
            "    case QStyle::PE_Frame:\n    case QStyle::PE_FrameFocusRect:\n    {\n        return;\n    }"
            _src "${_src}")
        string(REPLACE
            "painter->drawRoundedRect(frameRect, 3, 3);"
            "painter->drawRoundedRect(frameRect, 6, 6);"
            _src "${_src}")
        string(REPLACE
            "        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), \"HeaderBackground\"));\n        painter->drawRect(option->rect);\n        painter->restore();"
            "        painter->setBrush(ElaColorAnimation::getColor(widget, ElaThemeColor(_themeMode, BasicBaseAlpha), \"HeaderBackground\"));\n        painter->drawRect(option->rect);\n        painter->setPen(ElaThemeColor(_themeMode, BasicBaseLine));\n        painter->drawLine(option->rect.bottomLeft(), option->rect.bottomRight());\n        painter->restore();"
            _src "${_src}")
        string(REPLACE
            "            if (!vopt->text.isEmpty())\n            {\n                painter->setPen(isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));\n                painter->drawText(textRect, vopt->displayAlignment, vopt->text);\n            }"
            "            if (!vopt->text.isEmpty())\n            {\n                // btsearcher_tree_style_v2\n                QColor fgColor = isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable);\n                if (isEnable) {\n                    const QVariant fgVar = vopt->index.data(Qt::ForegroundRole);\n                    if (fgVar.canConvert<QBrush>()) {\n                        const QColor c = fgVar.value<QBrush>().color();\n                        if (c.isValid()) fgColor = c;\n                    } else if (fgVar.canConvert<QColor>()) {\n                        const QColor c = fgVar.value<QColor>();\n                        if (c.isValid()) fgColor = c;\n                    }\n                }\n                painter->setPen(fgColor);\n                QString text = vopt->text;\n                text.replace('\\n', ' ').replace('\\r', ' ');\n                painter->setFont(vopt->font);\n                const QRect clippedTextRect = textRect.intersected(itemRect).adjusted(0, 0, -6, 0);\n                painter->drawText(clippedTextRect, vopt->displayAlignment | Qt::TextSingleLine, vopt->fontMetrics.elidedText(text, vopt->textElideMode, qMax(0, clippedTextRect.width())));\n            }"
            _src "${_src}")
        file(WRITE "${_tree_style_cpp}" "${_src}")
    endif()
endif()

# Eliminate subpixel corner dot in ElaControlStyle::drawInputFrame
set(_ctrl_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaControlStyle.cpp")
if(EXISTS "${_ctrl_style_cpp}")
    file(READ "${_ctrl_style_cpp}" _src)
    if(NOT _src MATCHES "const QRectF frameRect = rect.adjusted")
        string(REPLACE
            "    radius = qBound(0.0, radius, qMin(rect.width(), rect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(rect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = rect.adjusted(1, 1, -1, -1);"
            "    const QRectF frameRect = rect.adjusted(0.5, 0.5, -0.5, -0.5);\n    radius = qBound(0.0, radius, qMin(frameRect.width(), frameRect.height()) / 2);\n    QPainterPath outerPath;\n    outerPath.addRoundedRect(frameRect, radius, radius);\n    QPainterPath borderPath = outerPath;\n    const QRectF innerRect = frameRect.adjusted(1, 1, -1, -1);"
            _src "${_src}")
        string(REPLACE
            "    if (isEnabled)\n    {\n        // 输入框在明暗主题下都保留中性底线 与按钮的高光方向独立\n        QLinearGradient gradient(0, rect.bottom(), 0, rect.bottom() - 2);\n        gradient.setColorAt(0.5, ElaThemeColor(themeMode, BasicBorderDeep));\n        gradient.setColorAt(1, stroke);\n        borderBrush = gradient;\n    }"
            "    if (isEnabled)\n    {\n        borderBrush = stroke;\n    }"
            _src "${_src}")
        file(WRITE "${_ctrl_style_cpp}" "${_src}")
    endif()
endif()

# Prevent CJK text right-edge clipping in ElaCheckBoxStyle
set(_check_style_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaCheckBoxStyle.cpp")
if(EXISTS "${_check_style_cpp}")
    file(READ "${_check_style_cpp}" _src)
    if(NOT _src MATCHES "textRect.adjust\\(0, 0, 8, 0\\)")
        string(REPLACE
            "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget);"
            "QRect textRect = subElementRect(SE_CheckBoxContents, bopt, widget).adjusted(0, 0, 8, 0);"
            _src "${_src}")
        file(WRITE "${_check_style_cpp}" "${_src}")
    endif()
endif()

# Fix ElaColorAnimation O(1) lookup + immutable QHash key (prevents Q_ASSERT(it.isUnused()) crash & eliminates per-cell child scan)
set(_color_anim_h "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaColorAnimation.h")
if(EXISTS "${_color_anim_h}")
    file(READ "${_color_anim_h}" _src)
    if(NOT _src MATCHES "btsearcher_immutable_color_key")
        string(REPLACE
            "    struct ColorKey {\n        QByteArray role;                 // 控件内绘制区域的稳定名称\n        QPersistentModelIndex index;     // 模型项身份 随模型行移动保持关联\n        const QObject* subject{nullptr}; // QAction 等对象的身份 不参与所有权\n\n        bool operator==(const ColorKey& other) const;\n        friend uint qHash(const ColorKey& key, uint seed)\n        {\n            return ::qHash(key.role, seed) ^ ::qHash(key.index, seed) ^ ::qHash(key.subject, seed);\n        }\n    };"
            "    // btsearcher_immutable_color_key\n    struct ColorKey {\n        QByteArray role;\n        int row{-1};\n        int column{-1};\n        quintptr internalId{0};\n        const QAbstractItemModel* model{nullptr};\n        const QObject* subject{nullptr};\n\n        bool operator==(const ColorKey& other) const;\n        friend size_t qHash(const ColorKey& key, size_t seed = 0)\n        {\n            return qHashMulti(seed, key.role, key.row, key.column, key.internalId, key.model, key.subject);\n        }\n    };"
            _src "${_src}")
        string(REPLACE
            "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项"
            "        QPointer<const QObject> subject; // 用于识别已销毁的菜单项\n        QPersistentModelIndex persistentIndex; // 仅用于清理失效条目 不参与哈希"
            _src "${_src}")
        string(REPLACE
            "    QColor _getColor(const ColorKey& key, const QColor& target, bool isImmediate);"
            "    QColor _getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate);"
            _src "${_src}")
        file(WRITE "${_color_anim_h}" "${_src}")
    endif()
endif()

set(_color_anim_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaColorAnimation.cpp")
if(EXISTS "${_color_anim_cpp}")
    file(READ "${_color_anim_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_immutable_color_key")
        string(REPLACE
            "    return _getAnimation(widget)->_getColor({role, QPersistentModelIndex(index), subject}, target, isImmediate);"
            "    // btsearcher_immutable_color_key\n    ColorKey key{role, index.isValid() ? index.row() : -1, index.isValid() ? index.column() : -1, index.isValid() ? index.internalId() : 0, index.isValid() ? index.model() : nullptr, subject};\n    return _getAnimation(widget)->_getColor(key, index, target, isImmediate);"
            _src "${_src}")
        string(REPLACE
            "        if ((color.isModelItem && !it.key().index.isValid()) || (it.key().subject && !color.subject))"
            "        if ((color.isModelItem && !color.persistentIndex.isValid()) || (it.key().subject && !color.subject))"
            _src "${_src}")
        string(REPLACE
            "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && index == other.index && subject == other.subject;\n}"
            "bool ElaColorAnimation::ColorKey::operator==(const ColorKey& other) const\n{\n    return role == other.role && row == other.row && column == other.column && internalId == other.internalId && model == other.model && subject == other.subject;\n}"
            _src "${_src}")
        string(REPLACE
            "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QColor& target, bool isImmediate)"
            "QColor ElaColorAnimation::_getColor(const ColorKey& key, const QModelIndex& rawIndex, const QColor& target, bool isImmediate)"
            _src "${_src}")
        string(REPLACE
            "        color.subject = key.subject;\n        color.isModelItem = key.index.isValid();"
            "        color.subject = key.subject;\n        color.persistentIndex = QPersistentModelIndex(rawIndex);\n        color.isModelItem = rawIndex.isValid();"
            _src "${_src}")
        string(REPLACE
            "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.key().index.isValid()) || (it.key().subject && !it.value().subject))"
            "        if (it.value().lastUse <= oldestUse || (it.value().isModelItem && !it.value().persistentIndex.isValid()) || (it.key().subject && !it.value().subject))"
            _src "${_src}")
    endif()
    if(NOT _src MATCHES "btsearcher_fast_anim_cache")
        string(REPLACE
            "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    auto* animation = widget->findChild<ElaColorAnimation*>(QString(), Qt::FindDirectChildrenOnly);\n    if (!animation)\n    {\n        animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    }\n    return animation;\n}"
            "ElaColorAnimation* ElaColorAnimation::_getAnimation(const QWidget* widget)\n{\n    // btsearcher_fast_anim_cache\n    static QHash<const QWidget*, ElaColorAnimation*> cache;\n    if (auto it = cache.constFind(widget); it != cache.constEnd()) {\n        return it.value();\n    }\n    auto* animation = new ElaColorAnimation(const_cast<QWidget*>(widget));\n    cache.insert(widget, animation);\n    QObject::connect(animation, &QObject::destroyed, [widget]() { cache.remove(widget); });\n    return animation;\n}"
            _src "${_src}")
    endif()
    file(WRITE "${_color_anim_cpp}" "${_src}")
endif()

# High-refresh-rate seamless smooth scrolling (120-240Hz synced QTimer + no stop/start stutter on rapid wheel ticks)
set(_scroll_anim_h "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaScrollAnimation.h")
if(EXISTS "${_scroll_anim_h}")
    set(_new_scroll_anim_h
"#ifndef ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_
#define ELAWORKSPACE_ELAWIDGETTOOLS_ELASCROLLANIMATION_H_

#include \"ElaWidgetToolsExport.h\"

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
")
    file(READ "${_scroll_anim_h}" _cur_sah)
    if(NOT _cur_sah STREQUAL _new_scroll_anim_h)
        file(WRITE "${_scroll_anim_h}" "${_new_scroll_anim_h}")
    endif()
endif()

set(_scroll_anim_cpp "${ELA_SRC_DIR}/ElaWidgetTools/Development/ElaScrollAnimation.cpp")
if(EXISTS "${_scroll_anim_cpp}")
    set(_new_scroll_anim_cpp
"#include \"ElaScrollAnimation.h\"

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
")
    file(READ "${_scroll_anim_cpp}" _cur_sac)
    if(NOT _cur_sac STREQUAL _new_scroll_anim_cpp)
        file(WRITE "${_scroll_anim_cpp}" "${_new_scroll_anim_cpp}")
    endif()
endif()

# Fix ElaScrollBar wheelEvent on Wayland (don't treat physical mouse wheel ScrollUpdate+pixelDelta as touchpad bypass; ensure responsive step on ScrollPerPixel)
set(_scroll_bar_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaScrollBar.cpp")
if(EXISTS "${_scroll_bar_cpp}")
    file(READ "${_scroll_bar_cpp}" _src)
    if(_src MATCHES "btsearcher_wayland_smooth_wheel" AND NOT _src MATCHES "btsearcher_wayland_smooth_wheel_v2")
        string(REPLACE
            "    // btsearcher_wayland_smooth_wheel\n    const bool isTouchInput = (event->deviceType() == QInputDevice::DeviceType::TouchPad || event->deviceType() == QInputDevice::DeviceType::TouchScreen || event->phase() != Qt::NoScrollPhase);\n    const bool pixelInput = isTouchInput && !event->pixelDelta().isNull();"
            "    // btsearcher_wayland_smooth_wheel_v2\n    const QPoint ang = event->angleDelta();\n    const QPoint pix = event->pixelDelta();\n    const bool isDiscreteWheelDetent = !ang.isNull() && ((qAbs(ang.y()) >= 120 || qAbs(ang.x()) >= 120) || (ang.y() != 0 && (qAbs(ang.y()) % 120) == 0) || (ang.x() != 0 && (qAbs(ang.x()) % 120) == 0));\n    const bool isTouchInput = !isDiscreteWheelDetent && (event->deviceType() == QInputDevice::DeviceType::TouchPad || event->deviceType() == QInputDevice::DeviceType::TouchScreen || event->phase() == Qt::ScrollMomentum || (event->source() == Qt::MouseEventSynthesizedBySystem && !pix.isNull()));\n    const bool pixelInput = isTouchInput && !pix.isNull();"
            _src "${_src}")
        file(WRITE "${_scroll_bar_cpp}" "${_src}")
    elseif(NOT _src MATCHES "btsearcher_wayland_smooth_wheel")
        string(REPLACE
            "#include <QWheelEvent>"
            "#include <QWheelEvent>\n#include <QInputDevice>"
            _src "${_src}")
        string(REPLACE
            "    const bool pixelInput = !event->pixelDelta().isNull();\n    const auto delta = pixelInput ? event->pixelDelta() : event->angleDelta();\n    const int movement = orientation() == Qt::Horizontal && delta.x() != 0 ? delta.x() : delta.y();\n    if (movement == 0)\n    {\n        event->ignore();\n        return;\n    }\n    if (pixelInput)\n    {\n        d->_scrollAnimation->stop();\n        const QScopedValueRollback<bool> updating(d->_isUpdatingScroll, true);\n        d->_pixelRemainder -= movement / d->_getScrollScale();\n        const int steps = static_cast<int>(d->_pixelRemainder);\n        d->_pixelRemainder -= steps;\n        const int previous = value();\n        setValue(previous + steps);\n        event->setAccepted(value() != previous || (movement < 0 ? value() < maximum() : value() > minimum()));\n    }\n    else\n    {\n        const qreal steps = -movement / 120.0;\n        const bool pageScroll = event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::ShiftModifier);\n        const qreal distance = pageScroll ? qBound(-1.0, steps, 1.0) * pageStep() : steps * QApplication::wheelScrollLines() * singleStep();\n        event->setAccepted(d->_scroll(distance));\n    }"
            "    // btsearcher_wayland_smooth_wheel_v2\n    const QPoint ang = event->angleDelta();\n    const QPoint pix = event->pixelDelta();\n    const bool isDiscreteWheelDetent = !ang.isNull() && ((qAbs(ang.y()) >= 120 || qAbs(ang.x()) >= 120) || (ang.y() != 0 && (qAbs(ang.y()) % 120) == 0) || (ang.x() != 0 && (qAbs(ang.x()) % 120) == 0));\n    const bool isTouchInput = !isDiscreteWheelDetent && (event->deviceType() == QInputDevice::DeviceType::TouchPad || event->deviceType() == QInputDevice::DeviceType::TouchScreen || event->phase() == Qt::ScrollMomentum || (event->source() == Qt::MouseEventSynthesizedBySystem && !pix.isNull()));\n    const bool pixelInput = isTouchInput && !pix.isNull();\n    const bool useAngle = !pixelInput && !ang.isNull();\n    const auto delta = (pixelInput || !useAngle) ? pix : ang;\n    const int movement = orientation() == Qt::Horizontal && delta.x() != 0 ? delta.x() : delta.y();\n    if (movement == 0)\n    {\n        event->ignore();\n        return;\n    }\n    if (pixelInput)\n    {\n        d->_scrollAnimation->stop();\n        const QScopedValueRollback<bool> updating(d->_isUpdatingScroll, true);\n        d->_pixelRemainder -= movement / d->_getScrollScale();\n        const int steps = static_cast<int>(d->_pixelRemainder);\n        d->_pixelRemainder -= steps;\n        const int previous = value();\n        setValue(previous + steps);\n        event->setAccepted(value() != previous || (movement < 0 ? value() < maximum() : value() > minimum()));\n    }\n    else\n    {\n        const qreal steps = useAngle ? (-movement / 120.0) : (-movement / 40.0);\n        const bool pageScroll = event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::ShiftModifier);\n        const qreal scale = d->_getScrollScale();\n        const qreal stepUnit = (scale <= 1.5) ? qMax(static_cast<qreal>(singleStep()), 32.0) : qMax(1.0, static_cast<qreal>(singleStep()));\n        const qreal distance = pageScroll ? qBound(-1.0, steps, 1.0) * pageStep() : steps * QApplication::wheelScrollLines() * stepUnit;\n        event->setAccepted(d->_scroll(distance));\n    }"
            _src "${_src}")
        file(WRITE "${_scroll_bar_cpp}" "${_src}")
    endif()
endif()

# Avoid interrupting smooth scroll on harmless rangeChanged and avoid full-table repaint on same-row mouseMove
set(_scroll_bar_priv_cpp "${ELA_SRC_DIR}/ElaWidgetTools/private/ElaScrollBarPrivate.cpp")
if(EXISTS "${_scroll_bar_priv_cpp}")
    file(READ "${_scroll_bar_priv_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_preserve_scroll_anim")
        string(REPLACE
            "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    _scrollAnimation->stop();"
            "void ElaScrollBarPrivate::onRangeChanged(int min, int max)\n{\n    Q_Q(ElaScrollBar);\n    // btsearcher_preserve_scroll_anim\n    if (max <= min || q->value() > max || q->value() < min) { _scrollAnimation->stop(); }"
            _src "${_src}")
        file(WRITE "${_scroll_bar_priv_cpp}" "${_src}")
    endif()
endif()

set(_table_view_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaTableView.cpp")
if(EXISTS "${_table_view_cpp}")
    file(READ "${_table_view_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_hover_row_guard")
        string(REPLACE
            "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        d->_tableViewStyle->setCurrentHoverRow(indexAt(event->pos()).row());\n        update();\n    }"
            "    if (selectionBehavior() == QAbstractItemView::SelectRows)\n    {\n        // btsearcher_hover_row_guard\n        const int row = indexAt(event->pos()).row();\n        if (d->_tableViewStyle->getCurrentHoverRow() != row) {\n            d->_tableViewStyle->setCurrentHoverRow(row);\n            viewport()->update();\n        }\n    }"
            _src "${_src}")
        file(WRITE "${_table_view_cpp}" "${_src}")
    endif()
endif()

set(_tree_view_cpp "${ELA_SRC_DIR}/ElaWidgetTools/ElaTreeView.cpp")
if(EXISTS "${_tree_view_cpp}")
    file(READ "${_tree_view_cpp}" _src)
    if(NOT _src MATCHES "btsearcher_tree_no_range_anim")
        string(REPLACE
            "    hScrollBar->setIsAnimation(true);"
            "    // btsearcher_tree_no_range_anim\n    hScrollBar->setIsAnimation(false);"
            _src "${_src}")
        string(REPLACE
            "    vScrollBar->setIsAnimation(true);"
            "    vScrollBar->setIsAnimation(false);"
            _src "${_src}")
        file(WRITE "${_tree_view_cpp}" "${_src}")
    endif()
endif()

# Remove Windows YaHei-specific upward text shift in ElaSpinBox / ElaDoubleSpinBox
foreach(_spin_file IN ITEMS "ElaSpinBox.cpp" "ElaDoubleSpinBox.cpp")
    set(_spin_path "${ELA_SRC_DIR}/ElaWidgetTools/${_spin_file}")
    if(EXISTS "${_spin_path}")
        file(READ "${_spin_path}" _src)
        if(_src MATCHES "padding-bottom:3px;")
            string(REPLACE "padding-bottom:3px;" "padding-bottom:0px;" _src "${_src}")
            file(WRITE "${_spin_path}" "${_src}")
        endif()
    endif()
endforeach()

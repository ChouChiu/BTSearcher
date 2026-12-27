// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ThemeManager.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QPalette>
#include <QPixmapCache>
#include <QPointer>
#include <QStyleFactory>
#include <QStyleHints>
#include <QWidget>

#include <ElaApplication.h>
#include <ElaIcon.h>
#include <ElaTheme.h>
#include <algorithm>
#include <cmath>

static void initBtSearcherEmbeddedResources() { // NOLINT(misc-use-anonymous-namespace)
    Q_INIT_RESOURCE(resources);
    Q_INIT_RESOURCE(btsearcher_app_assets);
}

namespace btsearcher {
namespace {

bool& elaInitialized() {
    static bool initialized = false;
    return initialized;
}

QColor compositeOver(const QColor& backdrop, const QColor& fg) {
    if (!fg.isValid()) {
        return backdrop;
    }
    const qreal a = fg.alphaF();
    if (a >= 0.999) {
        return QColor(fg.red(), fg.green(), fg.blue());
    }
    const qreal inv = 1.0 - a;
    return QColor::fromRgbF(static_cast<float>(backdrop.redF() * inv + fg.redF() * a),
                            static_cast<float>(backdrop.greenF() * inv + fg.greenF() * a),
                            static_cast<float>(backdrop.blueF() * inv + fg.blueF() * a));
}

QPalette buildElaSyncedPalette(ElaThemeType::ThemeMode mode) {
    const bool dark = (mode == ElaThemeType::Dark);
    QPalette pal;

    const QColor window =
        compositeOver(dark ? QColor(32, 32, 32) : QColor(243, 243, 243), ElaThemeColor(mode, WindowBase));
    const QColor base = dark ? QColor(39, 39, 42) : QColor(255, 255, 255);
    const QColor altBase = dark ? QColor(45, 45, 49) : QColor(246, 248, 250);
    const QColor text = compositeOver(base, ElaThemeColor(mode, BasicText));
    const QColor muted = compositeOver(base, ElaThemeColor(mode, BasicTextNoFocus));
    const QColor disabledText = compositeOver(base, ElaThemeColor(mode, BasicTextDisable));
    const QColor button = compositeOver(window, ElaThemeColor(mode, BasicBase));
    const QColor border = compositeOver(window, ElaThemeColor(mode, BasicBorder));
    const QColor accent = compositeOver(window, ElaThemeColor(mode, PrimaryNormal));
    const QColor accentText = compositeOver(accent, ElaThemeColor(mode, BasicTextInvert));
    const QColor link = dark ? QColor(96, 188, 255) : QColor(0, 95, 184);
    const QColor linkVisited = dark ? QColor(186, 148, 255) : QColor(102, 56, 168);

    auto setAll = [&pal](QPalette::ColorRole role, const QColor& active, const QColor& disabled) {
        pal.setColor(QPalette::Active, role, active);
        pal.setColor(QPalette::Inactive, role, active);
        pal.setColor(QPalette::Disabled, role, disabled);
    };

    setAll(QPalette::Window, window, window);
    setAll(QPalette::WindowText, text, disabledText);
    setAll(QPalette::Base, base, window);
    setAll(QPalette::AlternateBase, altBase, window);
    setAll(QPalette::Text, text, disabledText);
    setAll(QPalette::PlaceholderText, muted, disabledText);
    setAll(QPalette::Button, button, compositeOver(window, ElaThemeColor(mode, BasicDisable)));
    setAll(QPalette::ButtonText, text, disabledText);
    setAll(QPalette::BrightText, accentText, disabledText);
    setAll(QPalette::Mid, border, border);
    setAll(QPalette::Midlight, compositeOver(window, ElaThemeColor(mode, BasicBaseLine)), border);
    setAll(QPalette::Dark, compositeOver(window, ElaThemeColor(mode, BasicBorderDeep)), border);
    setAll(QPalette::Highlight, accent, compositeOver(window, ElaThemeColor(mode, PrimaryDisabled)));
    setAll(QPalette::HighlightedText, accentText, disabledText);
    setAll(QPalette::Link, link, disabledText);
    setAll(QPalette::LinkVisited, linkVisited, disabledText);
    setAll(QPalette::ToolTipBase, compositeOver(window, ElaThemeColor(mode, PopupBase)),
           compositeOver(window, ElaThemeColor(mode, PopupBase)));
    setAll(QPalette::ToolTipText, text, disabledText);

    return pal;
}

void refreshTopLevelWidgets() {
    QPixmapCache::clear();
    QList<QPointer<QWidget>> widgets;
    for (QWidget* w : QApplication::allWidgets()) {
        widgets.append(w);
    }
    for (const QPointer<QWidget>& w : widgets) {
        if (!w) {
            continue;
        }
        QEvent paletteEvent(QEvent::ApplicationPaletteChange);
        QCoreApplication::sendEvent(w.data(), &paletteEvent);
        w->update();
    }
}

} // namespace

void ThemeManager::ensureResourcesInitialized() {
    initBtSearcherEmbeddedResources();

    if (!elaInitialized() && QApplication::instance() != nullptr) {
        elaInitialized() = true;
        const QFont nativeFont = QApplication::font();
#ifndef Q_OS_WIN
        if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion")); fusion != nullptr) {
            QApplication::setStyle(fusion);
        }
#endif
        eApp->init();
#ifndef Q_OS_WIN
        QFont restored = nativeFont;
        if (restored.pixelSize() <= 0 && restored.pointSize() <= 0) {
            restored.setPixelSize(13);
        }
        QApplication::setFont(restored);
#endif
    }
}

bool ThemeManager::isDarkTheme(const QString& themeName) {
    const QString normalized = themeName.trimmed().toLower();
    if (normalized == QLatin1String("dark")) {
        return true;
    }
    if (normalized == QLatin1String("light")) {
        return false;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
        if (hints->colorScheme() == Qt::ColorScheme::Dark) {
            return true;
        }
        if (hints->colorScheme() == Qt::ColorScheme::Light) {
            return false;
        }
    }
#endif
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

bool ThemeManager::isCurrentlyDark() {
    return eTheme->getThemeMode() == ElaThemeType::Dark;
}

QIcon ThemeManager::fluentIcon(ElaIconType::IconName iconName, int pixelSize) {
    ensureResourcesInitialized();
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    return ElaIcon::getInstance()->getElaIcon(iconName, pixelSize, ElaThemeColor(mode, BasicText));
}

QColor ThemeManager::blendColors(const QColor& base, const QColor& tint, qreal ratio) {
    const qreal clamped = std::clamp(ratio, 0.0, 1.0);
    const qreal inv = 1.0 - clamped;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * clamped),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * clamped),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * clamped));
}

QColor ThemeManager::mutedTextColor(const QPalette& palette) {
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    const QColor placeholder = palette.color(QPalette::PlaceholderText);
    if (placeholder.isValid() && std::abs(placeholder.lightness() - window.lightness()) >= 60) {
        return placeholder;
    }
    return blendColors(text, window, 0.38);
}

void ThemeManager::applyTheme(QApplication& app, const QString& themeName) {
    ensureResourcesInitialized();

    const QString normalized = themeName.trimmed().toLower();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (normalized == QLatin1String("light")) {
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->setColorScheme(Qt::ColorScheme::Light);
        }
    } else if (normalized == QLatin1String("dark")) {
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->setColorScheme(Qt::ColorScheme::Dark);
        }
    } else {
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->unsetColorScheme();
        }
    }
#endif

    const ElaThemeType::ThemeMode targetMode = isDarkTheme(normalized) ? ElaThemeType::Dark : ElaThemeType::Light;
    if (eTheme->getThemeMode() != targetMode) {
        eTheme->setThemeMode(targetMode);
    }

    QApplication::setPalette(buildElaSyncedPalette(targetMode));
    app.setStyleSheet(QString());
    refreshTopLevelWidgets();
}

} // namespace btsearcher

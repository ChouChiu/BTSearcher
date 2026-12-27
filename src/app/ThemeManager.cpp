// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ThemeManager.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QList>
#include <QPalette>
#include <QPixmapCache>
#include <QPointer>
#include <QStyle>
#include <QStyleHints>
#include <QWidget>

#include <algorithm>
#include <optional>

// Q_INIT_RESOURCE expands to an extern declaration that must live in the global namespace.
static void initBtSearcherEmbeddedResources() { // NOLINT(misc-use-anonymous-namespace)
    Q_INIT_RESOURCE(resources);
    Q_INIT_RESOURCE(btsearcher_app_assets);
}

namespace btsearcher {
namespace {

std::optional<QPalette>& startupSystemPalette() {
    static std::optional<QPalette> palette;
    return palette;
}

std::optional<QString>& startupIconThemeName() {
    static std::optional<QString> iconTheme;
    return iconTheme;
}

std::optional<QString>& startupFallbackIconThemeName() {
    static std::optional<QString> fallbackTheme;
    return fallbackTheme;
}

bool paletteIsDark(const QPalette& palette) {
    return palette.color(QPalette::Window).lightness() < 128;
}

QStringList ensureSystemIconSearchPaths() {
    QStringList searchPaths = QIcon::themeSearchPaths();
    bool changed = false;
    for (const QString& candidate : {QStringLiteral("/usr/share/icons"), QStringLiteral("/usr/local/share/icons")}) {
        if (!searchPaths.contains(candidate) && QDir(candidate).exists()) {
            searchPaths.append(candidate);
            changed = true;
        }
    }
    if (changed) {
        QIcon::setThemeSearchPaths(searchPaths);
    }
    return searchPaths;
}

bool iconThemeExists(const QString& themeName) {
    if (themeName.trimmed().isEmpty()) {
        return false;
    }
    const QStringList searchPaths = ensureSystemIconSearchPaths();
    const QString indexRelativePath = QStringLiteral("%1/index.theme").arg(themeName);
    return std::ranges::any_of(searchPaths, [&indexRelativePath](const QString& basePath) {
        return QDir(basePath).exists(indexRelativePath);
    });
}

void applyMatchingIconTheme(const QString& normalizedMode, bool targetDark) {
    auto& initialTheme = startupIconThemeName();
    if (!initialTheme.has_value()) {
        initialTheme = QIcon::themeName();
    }
    auto& initialFallback = startupFallbackIconThemeName();
    if (!initialFallback.has_value()) {
        initialFallback = QIcon::fallbackThemeName();
    }

    const QString baseStartup = initialTheme->trimmed();
    QString desiredTheme;

    if (targetDark) {
        if (baseStartup.endsWith(QLatin1String("-dark"), Qt::CaseInsensitive) && iconThemeExists(baseStartup)) {
            desiredTheme = baseStartup;
        } else if (!baseStartup.isEmpty() && iconThemeExists(baseStartup + QStringLiteral("-dark"))) {
            desiredTheme = baseStartup + QStringLiteral("-dark");
        } else if (iconThemeExists(QStringLiteral("breeze-dark"))) {
            desiredTheme = QStringLiteral("breeze-dark");
        }
    } else {
        if (normalizedMode == QLatin1String("system") && !baseStartup.isEmpty() &&
            !baseStartup.endsWith(QLatin1String("-dark"), Qt::CaseInsensitive) && iconThemeExists(baseStartup)) {
            desiredTheme = baseStartup;
        } else if (baseStartup.endsWith(QLatin1String("-dark"), Qt::CaseInsensitive)) {
            const QString stripped = baseStartup.left(baseStartup.size() - 5);
            if (iconThemeExists(stripped)) {
                desiredTheme = stripped;
            }
        }
        if (desiredTheme.isEmpty() && iconThemeExists(QStringLiteral("breeze"))) {
            desiredTheme = QStringLiteral("breeze");
        } else if (desiredTheme.isEmpty() && !baseStartup.isEmpty() && iconThemeExists(baseStartup)) {
            desiredTheme = baseStartup;
        }
    }

    if (!desiredTheme.isEmpty()) {
        ensureSystemIconSearchPaths();
        if (QIcon::themeName() != desiredTheme) {
            QIcon::setThemeName(desiredTheme);
        }
        const QString desiredFallback =
            (normalizedMode == QLatin1String("system") && !initialFallback->isEmpty() && !targetDark) ? *initialFallback
                                                                                                      : desiredTheme;
        if (QIcon::fallbackThemeName() != desiredFallback) {
            QIcon::setFallbackThemeName(desiredFallback);
        }
    }
}

void setRoleAllGroups(QPalette& palette, QPalette::ColorRole role, const QColor& activeColor,
                      const QColor& disabledColor) {
    palette.setColor(QPalette::Active, role, activeColor);
    palette.setColor(QPalette::Inactive, role, activeColor);
    palette.setColor(QPalette::Disabled, role, disabledColor);
}

void applyExplicitLinkColors(QPalette& palette, bool dark) {
    const QColor link = dark ? QColor(88, 190, 242) : QColor(26, 111, 212);
    const QColor linkVisited = dark ? QColor(179, 136, 255) : QColor(106, 62, 161);
    const QColor disabledLink = palette.color(QPalette::Disabled, QPalette::Text);
    setRoleAllGroups(palette, QPalette::Link, link, disabledLink);
    setRoleAllGroups(palette, QPalette::LinkVisited, linkVisited, disabledLink);
}

QPalette buildNativeLightPalette() {
    QPalette palette;
    const QColor window(239, 240, 241);
    const QColor windowText(35, 38, 41);
    const QColor base(252, 252, 252);
    const QColor altBase(245, 246, 247);
    const QColor button(239, 240, 241);
    const QColor highlight(61, 174, 233);
    const QColor highlightedText(252, 252, 252);
    const QColor placeholder(104, 117, 130);
    const QColor disabledText(149, 165, 166);

    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, altBase);
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::ToolTipText, windowText);
    palette.setColor(QPalette::Button, button);
    palette.setColor(QPalette::BrightText, QColor(255, 255, 255));
    palette.setColor(QPalette::Light, QColor(255, 255, 255));
    palette.setColor(QPalette::Midlight, QColor(227, 229, 231));
    palette.setColor(QPalette::Mid, QColor(189, 195, 199));
    palette.setColor(QPalette::Dark, QColor(149, 165, 166));
    palette.setColor(QPalette::Shadow, QColor(118, 121, 124));
    palette.setColor(QPalette::Highlight, highlight);
    palette.setColor(QPalette::HighlightedText, highlightedText);

    setRoleAllGroups(palette, QPalette::WindowText, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::Text, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::ButtonText, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::PlaceholderText, placeholder, disabledText);
    applyExplicitLinkColors(palette, false);
    return palette;
}

QPalette buildNativeDarkPalette() {
    QPalette palette;
    const QColor window(42, 46, 50);
    const QColor windowText(239, 240, 241);
    const QColor base(27, 30, 32);
    const QColor altBase(35, 38, 41);
    const QColor button(49, 54, 59);
    const QColor highlight(61, 174, 233);
    const QColor highlightedText(252, 252, 252);
    const QColor placeholder(158, 171, 182);
    const QColor disabledText(127, 140, 141);

    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, altBase);
    palette.setColor(QPalette::ToolTipBase, button);
    palette.setColor(QPalette::ToolTipText, windowText);
    palette.setColor(QPalette::Button, button);
    palette.setColor(QPalette::BrightText, QColor(255, 255, 255));
    palette.setColor(QPalette::Light, QColor(71, 80, 87));
    palette.setColor(QPalette::Midlight, QColor(59, 65, 71));
    palette.setColor(QPalette::Mid, QColor(77, 85, 92));
    palette.setColor(QPalette::Dark, QColor(27, 30, 32));
    palette.setColor(QPalette::Shadow, QColor(18, 20, 22));
    palette.setColor(QPalette::Highlight, highlight);
    palette.setColor(QPalette::HighlightedText, highlightedText);

    setRoleAllGroups(palette, QPalette::WindowText, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::Text, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::ButtonText, windowText, disabledText);
    setRoleAllGroups(palette, QPalette::PlaceholderText, placeholder, disabledText);
    applyExplicitLinkColors(palette, true);
    return palette;
}

void refreshWidgetsAfterThemeChange() {
    QPixmapCache::clear();

    const QWidgetList rawWidgets = QApplication::allWidgets();
    QList<QPointer<QWidget>> widgets;
    widgets.reserve(rawWidgets.size());
    for (QWidget* widget : rawWidgets) {
        widgets.append(widget);
    }

    for (const QPointer<QWidget>& widget : widgets) {
        if (widget.isNull()) {
            continue;
        }
        if (!widget->styleSheet().isEmpty() && widget->style() != nullptr) {
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
        }
        QEvent themeEvent(QEvent::ThemeChange);
        QCoreApplication::sendEvent(widget, &themeEvent);
        widget->update();
    }
}

} // namespace

void ThemeManager::ensureResourcesInitialized() {
    static const bool initialized = []() {
        initBtSearcherEmbeddedResources();
        return true;
    }();
    (void)initialized;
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
        const Qt::ColorScheme scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#endif
    if (const auto& initial = startupSystemPalette(); initial.has_value()) {
        return paletteIsDark(*initial);
    }
    return paletteIsDark(QApplication::palette());
}

QString ThemeManager::loadStyleSheet(const QString& themeName) {
    Q_UNUSED(themeName);
    ensureResourcesInitialized();

    QFile file(QStringLiteral(":/styles/semantic.qss"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

void ThemeManager::applyTheme(QApplication& app, const QString& themeName) {
    ensureResourcesInitialized();

    auto& initialPalette = startupSystemPalette();
    if (!initialPalette.has_value()) {
        initialPalette = QApplication::palette();
    }

    const QString normalized = themeName.trimmed().toLower();

    if (normalized == QLatin1String("light")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->setColorScheme(Qt::ColorScheme::Light);
        }
#endif
        QPalette targetPalette = !paletteIsDark(*initialPalette) ? *initialPalette : buildNativeLightPalette();
        applyExplicitLinkColors(targetPalette, false);
        QApplication::setPalette(targetPalette);
    } else if (normalized == QLatin1String("dark")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->setColorScheme(Qt::ColorScheme::Dark);
        }
#endif
        QPalette targetPalette = paletteIsDark(*initialPalette) ? *initialPalette : buildNativeDarkPalette();
        applyExplicitLinkColors(targetPalette, true);
        QApplication::setPalette(targetPalette);
    } else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->unsetColorScheme();
        }
#endif
        QPalette targetPalette = *initialPalette;
        const bool dark = paletteIsDark(targetPalette);
        const QColor windowColor = targetPalette.color(QPalette::Window);
        const QColor linkColor = targetPalette.color(QPalette::Link);
        if (!linkColor.isValid() || std::abs(linkColor.lightness() - windowColor.lightness()) < 70) {
            applyExplicitLinkColors(targetPalette, dark);
        }
        QApplication::setPalette(targetPalette);
    }

    applyMatchingIconTheme(normalized, paletteIsDark(QApplication::palette()));

    // Keep QApplication::styleSheet empty so Qt never wraps native QStyle (e.g. KDE Breeze)
    // in QStyleSheetStyle, which otherwise breaks native QMenu rounded corners, opacity, and blur.
    app.setStyleSheet(QString());

    refreshWidgetsAfterThemeChange();
}

} // namespace btsearcher

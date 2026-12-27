// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ThemeManager.h"

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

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

bool paletteIsDark(const QPalette& palette) {
    return palette.color(QPalette::Window).lightness() < 128;
}

QPalette buildNativeLightPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(239, 240, 241));
    palette.setColor(QPalette::WindowText, QColor(35, 38, 41));
    palette.setColor(QPalette::Base, QColor(252, 252, 252));
    palette.setColor(QPalette::AlternateBase, QColor(245, 246, 247));
    palette.setColor(QPalette::ToolTipBase, QColor(252, 252, 252));
    palette.setColor(QPalette::ToolTipText, QColor(35, 38, 41));
    palette.setColor(QPalette::Text, QColor(35, 38, 41));
    palette.setColor(QPalette::Button, QColor(239, 240, 241));
    palette.setColor(QPalette::ButtonText, QColor(35, 38, 41));
    palette.setColor(QPalette::BrightText, QColor(255, 255, 255));
    palette.setColor(QPalette::Light, QColor(255, 255, 255));
    palette.setColor(QPalette::Midlight, QColor(227, 229, 231));
    palette.setColor(QPalette::Mid, QColor(189, 195, 199));
    palette.setColor(QPalette::Dark, QColor(149, 165, 166));
    palette.setColor(QPalette::Shadow, QColor(118, 121, 124));
    palette.setColor(QPalette::Highlight, QColor(61, 174, 233));
    palette.setColor(QPalette::HighlightedText, QColor(252, 252, 252));
    palette.setColor(QPalette::Link, QColor(41, 128, 185));
    palette.setColor(QPalette::LinkVisited, QColor(127, 140, 141));
    palette.setColor(QPalette::PlaceholderText, QColor(112, 125, 138));

    const QColor disabledText(149, 165, 166);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    return palette;
}

QPalette buildNativeDarkPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(42, 46, 50));
    palette.setColor(QPalette::WindowText, QColor(239, 240, 241));
    palette.setColor(QPalette::Base, QColor(27, 30, 32));
    palette.setColor(QPalette::AlternateBase, QColor(35, 38, 41));
    palette.setColor(QPalette::ToolTipBase, QColor(49, 54, 59));
    palette.setColor(QPalette::ToolTipText, QColor(239, 240, 241));
    palette.setColor(QPalette::Text, QColor(239, 240, 241));
    palette.setColor(QPalette::Button, QColor(49, 54, 59));
    palette.setColor(QPalette::ButtonText, QColor(239, 240, 241));
    palette.setColor(QPalette::BrightText, QColor(255, 255, 255));
    palette.setColor(QPalette::Light, QColor(71, 80, 87));
    palette.setColor(QPalette::Midlight, QColor(59, 65, 71));
    palette.setColor(QPalette::Mid, QColor(77, 85, 92));
    palette.setColor(QPalette::Dark, QColor(27, 30, 32));
    palette.setColor(QPalette::Shadow, QColor(18, 20, 22));
    palette.setColor(QPalette::Highlight, QColor(61, 174, 233));
    palette.setColor(QPalette::HighlightedText, QColor(252, 252, 252));
    palette.setColor(QPalette::Link, QColor(61, 174, 233));
    palette.setColor(QPalette::LinkVisited, QColor(155, 89, 182));
    palette.setColor(QPalette::PlaceholderText, QColor(149, 165, 166));

    const QColor disabledText(127, 140, 141);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    return palette;
}

} // namespace

void ThemeManager::ensureResourcesInitialized() {
    static const bool initialized = []() {
        initBtSearcherEmbeddedResources();
        return true;
    }();
    (void)initialized;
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
    ensureResourcesInitialized();
    const QString path =
        isDarkTheme(themeName) ? QStringLiteral(":/styles/dark.qss") : QStringLiteral(":/styles/light.qss");

    QFile file(path);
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
        if (!paletteIsDark(*initialPalette)) {
            QApplication::setPalette(*initialPalette);
        } else {
            QApplication::setPalette(buildNativeLightPalette());
        }
    } else if (normalized == QLatin1String("dark")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->setColorScheme(Qt::ColorScheme::Dark);
        }
#endif
        if (paletteIsDark(*initialPalette)) {
            QApplication::setPalette(*initialPalette);
        } else {
            QApplication::setPalette(buildNativeDarkPalette());
        }
    } else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
            hints->unsetColorScheme();
        }
#endif
        QApplication::setPalette(*initialPalette);
    }

    // Apply only minimal semantic QSS so native QStyle (e.g. KDE Breeze / Windows / macOS)
    // renders all standard widgets authentically.
    app.setStyleSheet(loadStyleSheet(themeName));
}

} // namespace btsearcher

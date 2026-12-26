// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/ThemeManager.h"

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

static void initBtSearcherEmbeddedResources() {
    Q_INIT_RESOURCE(resources);
    Q_INIT_RESOURCE(btsearcher_app_assets);
}

namespace btsearcher {
namespace {

QPalette buildLightPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#f8fafc")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f8fafc")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#2563eb")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#94a3b8")));
    return palette;
}

QPalette buildDarkPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#e2e8f0")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#0f172a")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#162033")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#1e293b")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#f1f5f9")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#e2e8f0")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#1e293b")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#e2e8f0")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#2563eb")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#64748b")));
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
        return hints->colorScheme() == Qt::ColorScheme::Dark;
    }
#endif
    return false;
}

QString ThemeManager::loadStyleSheet(const QString& themeName) {
    ensureResourcesInitialized();
    const QString path = isDarkTheme(themeName)
        ? QStringLiteral(":/styles/dark.qss")
        : QStringLiteral(":/styles/light.qss");

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

void ThemeManager::applyTheme(QApplication& app, const QString& themeName) {
    ensureResourcesInitialized();
    const bool dark = isDarkTheme(themeName);
    app.setPalette(dark ? buildDarkPalette() : buildLightPalette());
    app.setStyleSheet(loadStyleSheet(themeName));
}

} // namespace btsearcher

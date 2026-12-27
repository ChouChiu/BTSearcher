// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QColor>
#include <QString>

class QApplication;
class QPalette;

namespace btsearcher {

class ThemeManager {
public:
    static void ensureResourcesInitialized();
    static void applyTheme(QApplication& app, const QString& themeName);
    [[nodiscard]] static bool isDarkTheme(const QString& themeName);
    [[nodiscard]] static QString loadStyleSheet(const QString& themeName);
    [[nodiscard]] static QColor blendColors(const QColor& base, const QColor& tint, qreal ratio);
    [[nodiscard]] static QColor mutedTextColor(const QPalette& palette);
};

} // namespace btsearcher

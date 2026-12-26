// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>

class QApplication;

namespace btsearcher {

class ThemeManager {
public:
    static void ensureResourcesInitialized();
    static void applyTheme(QApplication& app, const QString& themeName);
    [[nodiscard]] static bool isDarkTheme(const QString& themeName);
    [[nodiscard]] static QString loadStyleSheet(const QString& themeName);
};

} // namespace btsearcher

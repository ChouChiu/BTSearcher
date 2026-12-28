// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QColor>
#include <QPalette>
#include <QString>
#include <QStringList>

namespace btsearcher {

struct PillColors {
    QColor background;
    QColor foreground;
};

[[nodiscard]] bool isActivePaletteDark();
[[nodiscard]] bool isSystemHighContrast();
[[nodiscard]] QString emDash();
[[nodiscard]] QString formatSeedersLeechers(int seeders, int leechers);
[[nodiscard]] QString localizedSiteDisplayName(const QString& siteId, const QString& fallback = QString());
[[nodiscard]] QStringList localizedSiteNames(const QStringList& names);

[[nodiscard]] QColor blendColors(const QColor& base, const QColor& tint, qreal alpha);
[[nodiscard]] double contrastRatio(const QColor& foreground, const QColor& background);

// WCAG AA text helpers (>= 6.0:1 in Light and >= 5.0:1 in Dark across table/tree/card surfaces).
[[nodiscard]] QColor mutedTableTextColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor ratingAccentColor(bool dark = isActivePaletteDark());

// WCAG AA >= 4.8:1 semantic status colors (seeder health & status indicators).
[[nodiscard]] QColor statusSuccessColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor statusWarningColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor statusDangerColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor seederStatusColor(int seeders, bool dark = isActivePaletteDark());

// WCAG AA >= 4.8:1 quality pill color pairs.
[[nodiscard]] PillColors video4kPillColors(bool dark = isActivePaletteDark());
[[nodiscard]] PillColors video1080pPillColors(bool dark = isActivePaletteDark());
[[nodiscard]] PillColors audioHighResPillColors(bool dark = isActivePaletteDark());

// WCAG 1.4.11 >= 3.0:1 UI boundary & selection helpers.
[[nodiscard]] QColor accessibleBorderColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor focusRingColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor selectedRowTintColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor selectedRowBorderColor(bool dark = isActivePaletteDark());
[[nodiscard]] QColor groupRowBackgroundColor(const QPalette& palette, bool dark = isActivePaletteDark());

} // namespace btsearcher

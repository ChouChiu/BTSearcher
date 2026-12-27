// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/ui/UiThemeHelpers.h"

#include <QGuiApplication>
#include <QStyleHints>

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
#include <QAccessibilityHints>
#endif

#include <algorithm>
#include <cmath>

namespace btsearcher {
namespace {

double srgbChannelToLinear(double channel) noexcept {
    if (channel <= 0.03928) {
        return channel / 12.92;
    }
    return std::pow((channel + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& color) noexcept {
    const double r = srgbChannelToLinear(color.redF());
    const double g = srgbChannelToLinear(color.greenF());
    const double b = srgbChannelToLinear(color.blueF());
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

QColor compositeOpaque(const QColor& foreground, const QColor& background) {
    if (foreground.alpha() >= 255) {
        return foreground;
    }
    return blendColors(background, foreground, foreground.alphaF());
}

} // namespace

bool isActivePaletteDark() {
    if (QGuiApplication::instance() == nullptr) {
        return false;
    }
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

bool isSystemHighContrast() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    if (const QStyleHints* hints = QGuiApplication::styleHints(); hints != nullptr) {
        if (const QAccessibilityHints* a11y = hints->accessibility();
            a11y != nullptr && a11y->contrastPreference() == Qt::ContrastPreference::HighContrast) {
            return true;
        }
    }
#endif
    if (QGuiApplication::instance() != nullptr) {
        const QPalette pal = QGuiApplication::palette();
        const QColor window = pal.color(QPalette::Window);
        const QColor text = pal.color(QPalette::WindowText);
        if ((window == Qt::black || window == Qt::white) && contrastRatio(text, window) >= 18.0) {
            return true;
        }
    }
    return false;
}

QString emDash() {
    return QStringLiteral("\u2014");
}

QString formatSeedersLeechers(int seeders, int leechers) {
    if (seeders < 0 && leechers < 0) {
        return emDash();
    }
    const QString sText = seeders >= 0 ? QString::number(seeders) : emDash();
    const QString lText = leechers >= 0 ? QString::number(leechers) : emDash();
    return QStringLiteral("%1 / %2").arg(sText, lText);
}

QColor blendColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal clamped = std::clamp(alpha, 0.0, 1.0);
    const qreal inv = 1.0 - clamped;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * clamped),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * clamped),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * clamped));
}

double contrastRatio(const QColor& foreground, const QColor& background) {
    const QColor resolvedBg = background.alpha() < 255 ? QColor(background.rgb()) : background;
    const QColor resolvedFg = compositeOpaque(foreground, resolvedBg);
    const double l1 = relativeLuminance(resolvedFg);
    const double l2 = relativeLuminance(resolvedBg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

QColor mutedTableTextColor(bool dark) {
    if (isSystemHighContrast() && QGuiApplication::instance() != nullptr) {
        return QGuiApplication::palette().color(QPalette::Text);
    }
    return dark ? QColor(0xb8, 0xb8, 0xbe) : QColor(0x54, 0x54, 0x54);
}

QColor ratingAccentColor(bool dark) {
    return dark ? QColor(0xfb, 0xbf, 0x24) : QColor(0x92, 0x40, 0x0e);
}

QColor statusSuccessColor(bool dark) {
    return dark ? QColor(0x4a, 0xde, 0x80) : QColor(0x14, 0x6c, 0x33);
}

QColor statusWarningColor(bool dark) {
    return dark ? QColor(0xfb, 0xbf, 0x24) : QColor(0x92, 0x40, 0x0e);
}

QColor statusDangerColor(bool dark) {
    return dark ? QColor(0xfc, 0xa5, 0xa5) : QColor(0xb9, 0x1c, 0x1c);
}

QColor seederStatusColor(int seeders, bool dark) {
    if (seeders >= 20) {
        return statusSuccessColor(dark);
    }
    if (seeders > 0) {
        return statusWarningColor(dark);
    }
    if (seeders == 0) {
        return statusDangerColor(dark);
    }
    return mutedTableTextColor(dark);
}

PillColors video4kPillColors(bool dark) {
    if (dark) {
        return {QColor(56, 189, 248, 44), QColor(0xba, 0xe6, 0xfd)};
    }
    return {QColor(2, 132, 199, 26), QColor(0x03, 0x53, 0x88)};
}

PillColors video1080pPillColors(bool dark) {
    if (dark) {
        return {QColor(74, 222, 128, 38), QColor(0x86, 0xef, 0xac)};
    }
    return {QColor(22, 163, 74, 24), QColor(0x14, 0x6c, 0x33)};
}

PillColors audioHighResPillColors(bool dark) {
    if (dark) {
        return {QColor(192, 132, 252, 44), QColor(0xe9, 0xd5, 0xff)};
    }
    return {QColor(147, 51, 234, 24), QColor(0x6b, 0x21, 0xa8)};
}

QColor accessibleBorderColor(bool dark) {
    if (isSystemHighContrast() && QGuiApplication::instance() != nullptr) {
        return QGuiApplication::palette().color(QPalette::WindowText);
    }
    return dark ? QColor(0x88, 0x88, 0x92) : QColor(0x82, 0x86, 0x8d);
}

QColor selectedRowTintColor(bool dark) {
    return dark ? QColor(0x60, 0xcd, 0xff, 42) : QColor(0x00, 0x67, 0xc0, 28);
}

QColor selectedRowBorderColor(bool dark) {
    return dark ? QColor(0x60, 0xcd, 0xff) : QColor(0x00, 0x67, 0xc0);
}

QColor groupRowBackgroundColor(const QPalette& palette, bool dark) {
    return blendColors(palette.color(QPalette::Base), palette.color(QPalette::Highlight), dark ? 0.11 : 0.06);
}

} // namespace btsearcher

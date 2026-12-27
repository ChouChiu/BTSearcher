// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>

#include <optional>

class QWidget;

namespace btsearcher {

enum class DialogTone {
    Info,
    Warning,
    Destructive,
};

[[nodiscard]] bool confirm(QWidget* parent, const QString& title, const QString& message,
                           const QString& confirmLabel = {}, const QString& cancelLabel = {},
                           DialogTone tone = DialogTone::Warning, bool defaultConfirm = false);

[[nodiscard]] std::optional<QString> promptText(QWidget* parent, const QString& title, const QString& label,
                                                const QString& initialValue = {}, const QString& placeholder = {},
                                                const QString& confirmLabel = {}, const QString& cancelLabel = {});

void showInfoToast(QWidget* parent, const QString& title, const QString& message, int displayMs = 2600);
void showSuccessToast(QWidget* parent, const QString& title, const QString& message, int displayMs = 2400);
void showWarningToast(QWidget* parent, const QString& title, const QString& message, int displayMs = 3600);
void showErrorToast(QWidget* parent, const QString& title, const QString& message, int displayMs = 4500);

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/ui/FluentDialogs.h"

#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

#include <ElaDialog.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaMessageBar.h>
#include <ElaPushButton.h>
#include <ElaText.h>
#include <ElaTheme.h>

namespace btsearcher {
namespace {

QWidget* resolveToastHost(QWidget* parent) {
    if (parent != nullptr) {
        if (QWidget* top = parent->window(); top != nullptr) {
            return top;
        }
        return parent;
    }
    return QApplication::activeWindow();
}

QColor iconColorForTone(DialogTone tone) {
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);
    switch (tone) {
    case DialogTone::Info:
        return ElaThemeColor(mode, PrimaryNormal);
    case DialogTone::Warning:
        return statusWarningColor(dark);
    case DialogTone::Destructive:
        return statusDangerColor(dark);
    }
    return ElaThemeColor(mode, PrimaryNormal);
}

ElaIconType::IconName iconGlyphForTone(DialogTone tone) noexcept {
    switch (tone) {
    case DialogTone::Info:
        return ElaIconType::CircleInfo;
    case DialogTone::Warning:
    case DialogTone::Destructive:
        return ElaIconType::TriangleExclamation;
    }
    return ElaIconType::CircleInfo;
}

} // namespace

bool confirm(QWidget* parent, const QString& title, const QString& message, const QString& confirmLabel,
             const QString& cancelLabel, DialogTone tone, bool defaultConfirm) {
    ElaDialog dialog(parent);
    dialog.setModal(true);
    dialog.setIsStayTop(false);
    dialog.setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dialog.setWindowTitle(title);
    dialog.setAccessibleName(title);
    dialog.setAccessibleDescription(message);
    dialog.setMinimumWidth(420);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 14, 20, 18);
    layout->setSpacing(14);

    auto* messageRow = new QHBoxLayout();
    messageRow->setSpacing(12);

    auto* iconLabel = new QLabel(&dialog);
    iconLabel->setPixmap(
        ElaIcon::getInstance()->getElaIcon(iconGlyphForTone(tone), 26, iconColorForTone(tone)).pixmap(26, 26));
    iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    messageRow->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* textLabel = new ElaText(&dialog);
    textLabel->setTextPixelSize(13);
    textLabel->setWordWrap(true);
    textLabel->setText(message);
    textLabel->setAccessibleName(message);
    messageRow->addWidget(textLabel, 1);
    layout->addLayout(messageRow);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);

    const QString effectiveCancel =
        cancelLabel.trimmed().isEmpty() ? QApplication::translate("btsearcher::FluentDialogs", "Cancel") : cancelLabel;
    const QString effectiveConfirm = confirmLabel.trimmed().isEmpty()
                                         ? QApplication::translate("btsearcher::FluentDialogs", "Confirm")
                                         : confirmLabel;

    auto* cancelBtn = new ElaPushButton(effectiveCancel, &dialog);
    cancelBtn->setAccessibleName(effectiveCancel);
    auto* confirmBtn = new ElaPushButton(effectiveConfirm, &dialog);
    confirmBtn->setAccessibleName(effectiveConfirm);
    confirmBtn->setIsAccent(true);

    if (defaultConfirm) {
        confirmBtn->setDefault(true);
        confirmBtn->setAutoDefault(true);
        cancelBtn->setAutoDefault(false);
    } else {
        cancelBtn->setDefault(true);
        cancelBtn->setAutoDefault(true);
        confirmBtn->setAutoDefault(false);
    }

    buttons->addWidget(cancelBtn);
    buttons->addWidget(confirmBtn);
    layout->addLayout(buttons);

    QObject::connect(confirmBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
    QWidget::setTabOrder(cancelBtn, confirmBtn);

    if (defaultConfirm) {
        confirmBtn->setFocus();
    } else {
        cancelBtn->setFocus();
    }

    dialog.adjustSize();
    return dialog.exec() == QDialog::Accepted;
}

std::optional<QString> promptText(QWidget* parent, const QString& title, const QString& label,
                                  const QString& initialValue, const QString& placeholder, const QString& confirmLabel,
                                  const QString& cancelLabel) {
    ElaDialog dialog(parent);
    dialog.setModal(true);
    dialog.setIsStayTop(false);
    dialog.setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dialog.setWindowTitle(title);
    dialog.setAccessibleName(title);
    dialog.setAccessibleDescription(label);
    dialog.setMinimumWidth(440);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 14, 20, 18);
    layout->setSpacing(12);

    auto* promptLabel = new ElaText(&dialog);
    promptLabel->setTextPixelSize(13);
    promptLabel->setWordWrap(true);
    promptLabel->setText(label);
    layout->addWidget(promptLabel);

    auto* edit = new ElaLineEdit(&dialog);
    edit->setText(initialValue);
    edit->setPlaceholderText(placeholder);
    edit->setAccessibleName(label.isEmpty() ? title : label);
    edit->selectAll();
    layout->addWidget(edit);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);

    const QString effectiveCancel =
        cancelLabel.trimmed().isEmpty() ? QApplication::translate("btsearcher::FluentDialogs", "Cancel") : cancelLabel;
    const QString effectiveConfirm =
        confirmLabel.trimmed().isEmpty() ? QApplication::translate("btsearcher::FluentDialogs", "OK") : confirmLabel;

    auto* cancelBtn = new ElaPushButton(effectiveCancel, &dialog);
    cancelBtn->setAccessibleName(effectiveCancel);
    cancelBtn->setAutoDefault(false);

    auto* confirmBtn = new ElaPushButton(effectiveConfirm, &dialog);
    confirmBtn->setAccessibleName(effectiveConfirm);
    confirmBtn->setIsAccent(true);
    confirmBtn->setDefault(true);
    confirmBtn->setAutoDefault(true);

    buttons->addWidget(cancelBtn);
    buttons->addWidget(confirmBtn);
    layout->addLayout(buttons);

    QObject::connect(edit, &QLineEdit::returnPressed, &dialog, &QDialog::accept);
    QObject::connect(confirmBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
    QWidget::setTabOrder(edit, cancelBtn);
    QWidget::setTabOrder(cancelBtn, confirmBtn);
    edit->setFocus();

    dialog.adjustSize();
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    return edit->text();
}

void showInfoToast(QWidget* parent, const QString& title, const QString& message, int displayMs) {
    ElaMessageBar::information(ElaMessageBarType::TopRight, title, message, displayMs, resolveToastHost(parent));
}

void showSuccessToast(QWidget* parent, const QString& title, const QString& message, int displayMs) {
    ElaMessageBar::success(ElaMessageBarType::TopRight, title, message, displayMs, resolveToastHost(parent));
}

void showWarningToast(QWidget* parent, const QString& title, const QString& message, int displayMs) {
    ElaMessageBar::warning(ElaMessageBarType::TopRight, title, message, displayMs, resolveToastHost(parent));
}

void showErrorToast(QWidget* parent, const QString& title, const QString& message, int displayMs) {
    ElaMessageBar::error(ElaMessageBarType::TopRight, title, message, displayMs, resolveToastHost(parent));
}

} // namespace btsearcher

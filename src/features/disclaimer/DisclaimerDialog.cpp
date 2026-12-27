// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerDialog.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <ElaCheckBox.h>
#include <ElaIcon.h>
#include <ElaMessageBar.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaText.h>
#include <ElaTheme.h>

namespace btsearcher {

DisclaimerDialog::DisclaimerDialog(QWidget* parent) : DisclaimerDialog(Mode::FirstLaunchAcceptance, parent) {}

DisclaimerDialog::DisclaimerDialog(Mode mode, QWidget* parent) : ElaDialog(parent), m_mode(mode) {
    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    setMinimumSize(580, 440);
    resize(640, 480);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(20, 14, 20, 18);
    rootLayout->setSpacing(12);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    headerLayout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);

    auto* headerText = new ElaText(this);
    headerText->setTextPixelSize(18);
    headerText->setIsBold(true);
    headerText->setWordWrap(true);
    m_headerLabel = headerText;
    headerLayout->addWidget(m_headerLabel, 1, Qt::AlignVCenter);
    rootLayout->addLayout(headerLayout);

    auto* textView = new ElaPlainTextEdit(this);
    textView->setReadOnly(true);
    textView->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    textView->setAccessibleName(tr("Legal disclaimer text"));
    m_textView = textView;
    rootLayout->addWidget(m_textView, 1);

    auto* footerLayout = new QHBoxLayout();
    footerLayout->setSpacing(8);
    footerLayout->addStretch(1);

    if (m_mode == Mode::FirstLaunchAcceptance) {
        auto* acceptCheck = new ElaCheckBox(this);
        acceptCheck->setChecked(false);
        m_acceptCheckBox = acceptCheck;
        rootLayout->addWidget(m_acceptCheckBox);

        auto* declineBtn = new ElaPushButton(this);
        auto* acceptBtn = new ElaPushButton(this);
        acceptBtn->setIsAccent(true);
        acceptBtn->setEnabled(false);
        acceptBtn->setDefault(true);

        m_declineButton = declineBtn;
        m_acceptButton = acceptBtn;
        footerLayout->addWidget(m_declineButton);
        footerLayout->addWidget(m_acceptButton);
        rootLayout->addLayout(footerLayout);

        connect(m_acceptCheckBox, &QCheckBox::toggled, m_acceptButton, &QPushButton::setEnabled);
        connect(m_acceptButton, &QPushButton::clicked, this, &QDialog::accept);
        connect(m_declineButton, &QPushButton::clicked, this, &QDialog::reject);

        QWidget::setTabOrder(m_textView, m_acceptCheckBox);
        QWidget::setTabOrder(m_acceptCheckBox, m_declineButton);
        QWidget::setTabOrder(m_declineButton, m_acceptButton);
    } else {
        auto* closeBtn = new ElaPushButton(this);
        closeBtn->setIsAccent(true);
        closeBtn->setDefault(true);
        m_closeButton = closeBtn;
        footerLayout->addWidget(m_closeButton);
        rootLayout->addLayout(footerLayout);

        connect(m_closeButton, &QPushButton::clicked, this, &QDialog::accept);
        QWidget::setTabOrder(m_textView, m_closeButton);
    }

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { updateIcons(); });

    updateIcons();
    retranslateUi();
}

QCheckBox* DisclaimerDialog::acceptCheckBox() const {
    return m_acceptCheckBox;
}

QPushButton* DisclaimerDialog::acceptButton() const {
    return m_acceptButton;
}

QPushButton* DisclaimerDialog::declineButton() const {
    return m_declineButton;
}

QPlainTextEdit* DisclaimerDialog::textView() const {
    return m_textView;
}

void DisclaimerDialog::retranslateUi() {
    setWindowTitle(tr("Legal Disclaimer"));
    setAccessibleName(tr("Legal Disclaimer"));
    m_headerLabel->setText(tr("Legal Disclaimer & Compliance Notice"));
    m_textView->setPlainText(DisclaimerService::fullDisclaimerText());

    if (m_acceptCheckBox != nullptr) {
        m_acceptCheckBox->setText(tr("I accept these terms, will only access legally authorized content, and will "
                                     "delete test downloads within 24 hours."));
    }
    if (m_acceptButton != nullptr) {
        m_acceptButton->setText(tr("Accept and Continue"));
    }
    if (m_declineButton != nullptr) {
        m_declineButton->setText(tr("Decline and Exit"));
    }
    if (m_closeButton != nullptr) {
        m_closeButton->setText(tr("Close"));
    }
}

bool DisclaimerDialog::ensureAccepted(DisclaimerService& service, QWidget* parent) {
    if (service.isAccepted()) {
        return true;
    }

    DisclaimerDialog dialog(Mode::FirstLaunchAcceptance, parent);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    if (auto res = service.recordAcceptance(); !res.has_value()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, tr("Legal Disclaimer"),
                               tr("Failed to save disclaimer acceptance: %1").arg(res.error()), 4000, parent);
        return false;
    }
    return true;
}

bool DisclaimerDialog::confirmCompliantAction(DisclaimerService& service, const QString& actionDescription,
                                              QWidget* parent) {
    if (service.isActionReminderSuppressedForSession()) {
        return true;
    }

    ElaDialog dialog(parent);
    dialog.setModal(true);
    dialog.setIsStayTop(false);
    dialog.setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dialog.setWindowTitle(tr("Compliance Confirmation"));
    dialog.setAccessibleName(tr("Compliance Confirmation"));
    dialog.setMinimumWidth(460);
    dialog.resize(480, 230);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 14, 20, 18);
    layout->setSpacing(12);

    auto* messageRow = new QHBoxLayout();
    messageRow->setSpacing(12);

    auto* iconLabel = new QLabel(&dialog);
    const QColor warnColor = ElaThemeColor(eTheme->getThemeMode(), StatusWarning);
    iconLabel->setPixmap(
        ElaIcon::getInstance()->getElaIcon(ElaIconType::TriangleExclamation, 28, warnColor).pixmap(28, 28));
    iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    messageRow->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* textLabel = new ElaText(&dialog);
    textLabel->setTextPixelSize(13);
    textLabel->setWordWrap(true);
    const QString actionText =
        actionDescription.trimmed().isEmpty() ? tr("perform this action") : actionDescription.trimmed();
    textLabel->setText(tr("Action: %1\n\n"
                          "Confirm that you are legally authorized to access this content and will delete "
                          "downloaded files within 24 hours.")
                           .arg(actionText));
    messageRow->addWidget(textLabel, 1);
    layout->addLayout(messageRow);

    auto* suppressCheck = new ElaCheckBox(tr("Don't remind me again during this session"), &dialog);
    suppressCheck->setChecked(false);
    layout->addWidget(suppressCheck);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);
    auto* cancelBtn = new ElaPushButton(tr("Cancel"), &dialog);
    auto* continueBtn = new ElaPushButton(tr("Continue"), &dialog);
    continueBtn->setIsAccent(true);
    continueBtn->setDefault(true);
    buttons->addWidget(cancelBtn);
    buttons->addWidget(continueBtn);
    layout->addLayout(buttons);

    QObject::connect(continueBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
    QWidget::setTabOrder(suppressCheck, cancelBtn);
    QWidget::setTabOrder(cancelBtn, continueBtn);

    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    if (suppressCheck->isChecked()) {
        service.setActionReminderSuppressedForSession(true);
    }
    return true;
}

void DisclaimerDialog::showDetails(QWidget* parent) {
    DisclaimerDialog dialog(Mode::ReadOnlyDetails, parent);
    dialog.exec();
}

void DisclaimerDialog::changeEvent(QEvent* event) {
    if (event != nullptr) {
        if (event->type() == QEvent::LanguageChange) {
            retranslateUi();
        } else if (event->type() == QEvent::StyleChange || event->type() == QEvent::ThemeChange) {
            updateIcons();
        }
    }
    ElaDialog::changeEvent(event);
}

void DisclaimerDialog::updateIcons() {
    if (m_iconLabel == nullptr) {
        return;
    }
    const QColor warnColor = ElaThemeColor(eTheme->getThemeMode(), StatusWarning);
    m_iconLabel->setPixmap(
        ElaIcon::getInstance()->getElaIcon(ElaIconType::TriangleExclamation, 24, warnColor).pixmap(24, 24));
}

} // namespace btsearcher

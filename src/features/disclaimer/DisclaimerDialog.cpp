// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerDialog.h"

#include <QCheckBox>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace btsearcher {

DisclaimerDialog::DisclaimerDialog(QWidget* parent)
    : DisclaimerDialog(Mode::FirstLaunchAcceptance, parent) {}

DisclaimerDialog::DisclaimerDialog(Mode mode, QWidget* parent)
    : QDialog(parent)
    , m_mode(mode) {
    setModal(true);
    setMinimumSize(580, 440);
    resize(640, 480);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(10);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    auto* iconLabel = new QLabel(this);
    iconLabel->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(28, 28));
    iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* titleLayout = new QVBoxLayout();
    titleLayout->setSpacing(2);
    m_headerLabel = new QLabel(this);
    QFont headerFont = m_headerLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSize(headerFont.pointSize() + 2);
    m_headerLabel->setFont(headerFont);
    m_headerLabel->setWordWrap(true);
    titleLayout->addWidget(m_headerLabel);

    m_subtitleLabel = new QLabel(this);
    m_subtitleLabel->setWordWrap(true);
    titleLayout->addWidget(m_subtitleLabel);

    headerLayout->addLayout(titleLayout, 1);
    rootLayout->addLayout(headerLayout);

    m_textView = new QPlainTextEdit(this);
    m_textView->setReadOnly(true);
    m_textView->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    rootLayout->addWidget(m_textView, 1);

    if (m_mode == Mode::FirstLaunchAcceptance) {
        m_acceptCheckBox = new QCheckBox(this);
        m_acceptCheckBox->setChecked(false);
        rootLayout->addWidget(m_acceptCheckBox);

        auto* buttonLayout = new QHBoxLayout();
        buttonLayout->addStretch(1);

        m_declineButton = new QPushButton(this);
        m_acceptButton = new QPushButton(this);
        m_acceptButton->setEnabled(false);
        m_acceptButton->setDefault(true);

        buttonLayout->addWidget(m_declineButton);
        buttonLayout->addWidget(m_acceptButton);
        rootLayout->addLayout(buttonLayout);

        connect(m_acceptCheckBox, &QCheckBox::toggled, m_acceptButton, &QPushButton::setEnabled);
        connect(m_acceptButton, &QPushButton::clicked, this, &QDialog::accept);
        connect(m_declineButton, &QPushButton::clicked, this, &QDialog::reject);
    } else {
        auto* buttonLayout = new QHBoxLayout();
        buttonLayout->addStretch(1);

        m_closeButton = new QPushButton(this);
        m_closeButton->setDefault(true);
        buttonLayout->addWidget(m_closeButton);
        rootLayout->addLayout(buttonLayout);

        connect(m_closeButton, &QPushButton::clicked, this, &QDialog::accept);
    }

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
    setWindowTitle(tr("Legal Disclaimer & Terms of Use"));
    m_headerLabel->setText(tr("Legal Disclaimer & Compliance Notice"));
    if (m_mode == Mode::FirstLaunchAcceptance) {
        m_subtitleLabel->setText(
            tr("You must read and accept the following terms before using BTSearcher.")
        );
    } else {
        m_subtitleLabel->setText(
            tr("Summary of legal responsibilities and terms governing BTSearcher.")
        );
    }
    m_textView->setPlainText(DisclaimerService::fullDisclaimerText());

    if (m_acceptCheckBox != nullptr) {
        m_acceptCheckBox->setText(
            tr("I have read and accept the disclaimer. I will only access legally authorized "
               "content and delete downloaded files within 24 hours.")
        );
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
        QMessageBox::warning(
            parent,
            tr("Legal Disclaimer"),
            tr("Failed to save disclaimer acceptance: %1").arg(res.error())
        );
        return false;
    }
    return true;
}

bool DisclaimerDialog::confirmCompliantAction(
    DisclaimerService& service,
    const QString& actionDescription,
    QWidget* parent
) {
    if (service.isActionReminderSuppressedForSession()) {
        return true;
    }

    QDialog dialog(parent);
    dialog.setModal(true);
    dialog.setWindowTitle(tr("Compliance Confirmation"));
    dialog.setMinimumWidth(460);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto* messageRow = new QHBoxLayout();
    messageRow->setSpacing(12);

    auto* iconLabel = new QLabel(&dialog);
    iconLabel->setPixmap(dialog.style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(28, 28));
    iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    messageRow->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* textLabel = new QLabel(&dialog);
    textLabel->setWordWrap(true);
    const QString actionText = actionDescription.trimmed().isEmpty()
        ? tr("perform this action")
        : actionDescription.trimmed();
    textLabel->setText(tr(
        "Action: %1\n\n"
        "Please confirm that you are legally entitled and authorized to access this content, "
        "and that any downloaded files will be deleted within 24 hours."
    ).arg(actionText));
    messageRow->addWidget(textLabel, 1);
    layout->addLayout(messageRow);

    auto* suppressCheck = new QCheckBox(
        tr("Don't remind me again during this session"),
        &dialog
    );
    suppressCheck->setChecked(false);
    layout->addWidget(suppressCheck);

    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch(1);

    auto* cancelButton = new QPushButton(tr("Cancel"), &dialog);
    auto* continueButton = new QPushButton(tr("Continue"), &dialog);
    continueButton->setDefault(true);

    buttonLayout->addWidget(cancelButton);
    buttonLayout->addWidget(continueButton);
    layout->addLayout(buttonLayout);

    QObject::connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(continueButton, &QPushButton::clicked, &dialog, &QDialog::accept);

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
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

} // namespace btsearcher

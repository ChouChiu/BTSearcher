// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace btsearcher {

DisclaimerDialog::DisclaimerDialog(QWidget* parent) : DisclaimerDialog(Mode::FirstLaunchAcceptance, parent) {}

DisclaimerDialog::DisclaimerDialog(Mode mode, QWidget* parent) : QDialog(parent), m_mode(mode) {
    setModal(true);
    setMinimumSize(580, 440);
    resize(640, 480);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(14, 14, 14, 14);
    rootLayout->setSpacing(10);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    headerLayout->addWidget(m_iconLabel, 0, Qt::AlignVCenter);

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
    m_subtitleLabel->setForegroundRole(QPalette::PlaceholderText);
    m_subtitleLabel->setVisible(m_mode == Mode::FirstLaunchAcceptance);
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

        m_buttonBox = new QDialogButtonBox(this);
        m_acceptButton = m_buttonBox->addButton(QString(), QDialogButtonBox::AcceptRole);
        m_declineButton = m_buttonBox->addButton(QString(), QDialogButtonBox::RejectRole);
        m_acceptButton->setEnabled(false);
        m_acceptButton->setDefault(true);
        rootLayout->addWidget(m_buttonBox);

        connect(m_acceptCheckBox, &QCheckBox::toggled, m_acceptButton, &QPushButton::setEnabled);
        connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    } else {
        m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
        m_closeButton = m_buttonBox->button(QDialogButtonBox::Close);
        if (m_closeButton != nullptr) {
            m_closeButton->setDefault(true);
        }
        rootLayout->addWidget(m_buttonBox);

        connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::accept);
    }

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
    setWindowTitle(tr("Legal Disclaimer & Terms of Use"));
    m_headerLabel->setText(tr("Legal Disclaimer & Compliance Notice"));
    if (m_mode == Mode::FirstLaunchAcceptance) {
        m_subtitleLabel->setText(tr("You must read and accept the following terms before using BTSearcher."));
    } else {
        m_subtitleLabel->setText(tr("Summary of legal responsibilities and terms governing BTSearcher."));
    }
    m_textView->setPlainText(DisclaimerService::fullDisclaimerText());

    if (m_acceptCheckBox != nullptr) {
        m_acceptCheckBox->setText(tr("I have read and accept the disclaimer. I will only access legally authorized "
                                     "content and delete downloaded files within 24 hours."));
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
        QMessageBox::warning(parent, tr("Legal Disclaimer"),
                             tr("Failed to save disclaimer acceptance: %1").arg(res.error()));
        return false;
    }
    return true;
}

bool DisclaimerDialog::confirmCompliantAction(DisclaimerService& service, const QString& actionDescription,
                                              QWidget* parent) {
    if (service.isActionReminderSuppressedForSession()) {
        return true;
    }

    QDialog dialog(parent);
    dialog.setModal(true);
    dialog.setWindowTitle(tr("Compliance Confirmation"));
    dialog.setMinimumWidth(460);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto* messageRow = new QHBoxLayout();
    messageRow->setSpacing(12);

    auto* iconLabel = new QLabel(&dialog);
    const QIcon warningIcon =
        QIcon::fromTheme(QStringLiteral("dialog-warning"), dialog.style()->standardIcon(QStyle::SP_MessageBoxWarning));
    iconLabel->setPixmap(warningIcon.pixmap(32, 32));
    iconLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    messageRow->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* textLabel = new QLabel(&dialog);
    textLabel->setWordWrap(true);
    const QString actionText =
        actionDescription.trimmed().isEmpty() ? tr("perform this action") : actionDescription.trimmed();
    textLabel->setText(tr("Action: %1\n\n"
                          "Please confirm that you are legally entitled and authorized to access this content, "
                          "and that any downloaded files will be deleted within 24 hours.")
                           .arg(actionText));
    messageRow->addWidget(textLabel, 1);
    layout->addLayout(messageRow);

    auto* suppressCheck = new QCheckBox(tr("Don't remind me again during this session"), &dialog);
    suppressCheck->setChecked(false);
    layout->addWidget(suppressCheck);

    auto* buttonBox = new QDialogButtonBox(&dialog);
    QPushButton* continueButton = buttonBox->addButton(tr("Continue"), QDialogButtonBox::AcceptRole);
    buttonBox->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    continueButton->setDefault(true);
    layout->addWidget(buttonBox);

    QObject::connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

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
    QDialog::changeEvent(event);
}

void DisclaimerDialog::updateIcons() {
    if (m_iconLabel == nullptr) {
        return;
    }
    const QIcon warningIcon =
        QIcon::fromTheme(QStringLiteral("dialog-warning"), style()->standardIcon(QStyle::SP_MessageBoxWarning));
    m_iconLabel->setPixmap(warningIcon.pixmap(32, 32));
}

} // namespace btsearcher

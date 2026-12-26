// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/CaptchaDialog.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace btsearcher {

CaptchaDialog::CaptchaDialog(
    const QByteArray& imageBytes,
    const QString& siteName,
    QWidget* parent
)
    : QDialog(parent) {
    setWindowTitle(tr("Verification Code - %1").arg(siteName));
    setModal(true);
    setMinimumWidth(360);

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(12);

    auto* instructionLabel = new QLabel(
        tr("%1 requires manual verification. Please enter the characters shown in the image below:")
            .arg(siteName),
        this
    );
    instructionLabel->setWordWrap(true);
    layout->addWidget(instructionLabel);

    m_imageLabel = new QLabel(this);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setFrameShape(QFrame::StyledPanel);
    m_imageLabel->setMinimumSize(220, 80);
    m_imageLabel->setContentsMargins(8, 8, 8, 8);

    QPixmap pixmap;
    if (pixmap.loadFromData(imageBytes) && !pixmap.isNull()) {
        constexpr int kMaxWidth = 360;
        constexpr int kMaxHeight = 160;
        if (pixmap.width() > kMaxWidth || pixmap.height() > kMaxHeight) {
            pixmap = pixmap.scaled(
                kMaxWidth,
                kMaxHeight,
                Qt::KeepAspectRatio,
                Qt::SmoothTransformation
            );
        }
        m_imageLabel->setPixmap(pixmap);
    } else {
        m_imageLabel->setText(tr("Unable to display verification image."));
    }
    layout->addWidget(m_imageLabel);

    m_codeEdit = new QLineEdit(this);
    m_codeEdit->setPlaceholderText(tr("Enter verification code"));
    m_codeEdit->setClearButtonEnabled(true);
    layout->addWidget(m_codeEdit);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        this
    );
    m_okButton = m_buttonBox->button(QDialogButtonBox::Ok);
    if (m_okButton) {
        m_okButton->setText(tr("Submit"));
        m_okButton->setEnabled(false);
    }
    layout->addWidget(m_buttonBox);

    connect(m_codeEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (m_okButton) {
            m_okButton->setEnabled(!text.trimmed().isEmpty());
        }
    });
    connect(m_codeEdit, &QLineEdit::returnPressed, this, [this]() {
        if (!captchaText().isEmpty()) {
            accept();
        }
    });
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_codeEdit->setFocus();
}

QString CaptchaDialog::captchaText() const {
    return m_codeEdit ? m_codeEdit->text().trimmed() : QString();
}

std::optional<QString> CaptchaDialog::prompt(
    const QByteArray& imageBytes,
    const QString& siteName,
    QWidget* parent
) {
    CaptchaDialog dialog(imageBytes, siteName, parent);
    if (dialog.exec() == QDialog::Accepted) {
        const QString code = dialog.captchaText();
        if (!code.isEmpty()) {
            return code;
        }
    }
    return std::nullopt;
}

} // namespace btsearcher

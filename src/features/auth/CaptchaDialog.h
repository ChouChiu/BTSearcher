// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QDialog>
#include <QString>

#include <optional>

class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace btsearcher {

class CaptchaDialog : public QDialog {
    Q_OBJECT

public:
    explicit CaptchaDialog(
        const QByteArray& imageBytes,
        const QString& siteName,
        QWidget* parent = nullptr
    );
    ~CaptchaDialog() override = default;

    [[nodiscard]] QString captchaText() const;

    [[nodiscard]] static std::optional<QString> prompt(
        const QByteArray& imageBytes,
        const QString& siteName,
        QWidget* parent = nullptr
    );

private:
    QLabel* m_imageLabel = nullptr;
    QLineEdit* m_codeEdit = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
    QPushButton* m_okButton = nullptr;
};

} // namespace btsearcher

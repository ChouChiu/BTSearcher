// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QDialog>

class QDialogButtonBox;
class QEvent;
class QLabel;
class QPlainTextEdit;
class QTabWidget;

namespace btsearcher {

class AboutDialog : public QDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);

    [[nodiscard]] QTabWidget* tabWidget() const noexcept;
    [[nodiscard]] QPlainTextEdit* disclaimerTextView() const noexcept;
    [[nodiscard]] QPlainTextEdit* licenseTextView() const noexcept;

    void retranslateUi();

protected:
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] static QString loadLicenseText();

    QTabWidget* m_tabWidget = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_versionLabel = nullptr;
    QLabel* m_descriptionLabel = nullptr;
    QLabel* m_featuresLabel = nullptr;
    QLabel* m_creditsLabel = nullptr;
    QPlainTextEdit* m_disclaimerView = nullptr;
    QPlainTextEdit* m_licenseView = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
};

} // namespace btsearcher

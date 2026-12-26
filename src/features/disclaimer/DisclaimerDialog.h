// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/disclaimer/DisclaimerService.h"

#include <QDialog>
#include <QString>

class QCheckBox;
class QDialogButtonBox;
class QEvent;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace btsearcher {

class DisclaimerDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        FirstLaunchAcceptance,
        ReadOnlyDetails
    };

    explicit DisclaimerDialog(QWidget* parent = nullptr);
    explicit DisclaimerDialog(Mode mode, QWidget* parent = nullptr);

    [[nodiscard]] QCheckBox* acceptCheckBox() const;
    [[nodiscard]] QPushButton* acceptButton() const;
    [[nodiscard]] QPushButton* declineButton() const;
    [[nodiscard]] QPlainTextEdit* textView() const;

    void retranslateUi();

    [[nodiscard]] static bool ensureAccepted(
        DisclaimerService& service,
        QWidget* parent = nullptr
    );
    [[nodiscard]] static bool confirmCompliantAction(
        DisclaimerService& service,
        const QString& actionDescription,
        QWidget* parent = nullptr
    );
    static void showDetails(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private:
    void updateIcons();

    Mode m_mode = Mode::FirstLaunchAcceptance;
    QLabel* m_iconLabel = nullptr;
    QLabel* m_headerLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QPlainTextEdit* m_textView = nullptr;
    QCheckBox* m_acceptCheckBox = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
    QPushButton* m_acceptButton = nullptr;
    QPushButton* m_declineButton = nullptr;
    QPushButton* m_closeButton = nullptr;
};

} // namespace btsearcher

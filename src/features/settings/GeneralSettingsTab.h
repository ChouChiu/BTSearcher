// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QComboBox;
class QEvent;
class QLabel;
class QPushButton;
class QSpinBox;

namespace btsearcher {

class GeneralSettingsTab : public QWidget {
    Q_OBJECT

public:
    explicit GeneralSettingsTab(QWidget* parent = nullptr);

    void load(const AppSettings& settings);
    void collectInto(AppSettings& settings) const;
    void retranslateUi();
    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFocusWidget() const noexcept;

signals:
    void resetDisclaimerRequested();
    void clearHistoryRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    QLabel* m_uiTitle = nullptr;
    QLabel* m_languageLabel = nullptr;
    QLabel* m_themeLabel = nullptr;
    QLabel* m_maxResultsLabel = nullptr;
    QLabel* m_dataTitle = nullptr;
    QComboBox* m_languageCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QSpinBox* m_maxResultsSpin = nullptr;
    QPushButton* m_resetDisclaimerButton = nullptr;
    QPushButton* m_clearHistoryButton = nullptr;
    QLabel* m_feedbackLabel = nullptr;
};

} // namespace btsearcher

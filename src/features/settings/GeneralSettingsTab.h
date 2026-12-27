// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QComboBox;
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

signals:
    void resetDisclaimerRequested();
    void clearHistoryRequested();

private:
    QComboBox* m_languageCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QSpinBox* m_maxResultsSpin = nullptr;
    QPushButton* m_resetDisclaimerButton = nullptr;
    QPushButton* m_clearHistoryButton = nullptr;
    QLabel* m_feedbackLabel = nullptr;
};

} // namespace btsearcher

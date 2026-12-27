// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

namespace btsearcher {

class NetworkSettingsTab : public QWidget {
    Q_OBJECT

public:
    explicit NetworkSettingsTab(QWidget* parent = nullptr);

    void load(const AppSettings& settings);
    void collectInto(AppSettings& settings) const;
    [[nodiscard]] int timeoutMs() const;

private:
    void updateProxyFieldsEnabled();

    QCheckBox* m_proxyEnabledCheck = nullptr;
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyHostEdit = nullptr;
    QSpinBox* m_proxyPortSpin = nullptr;
    QLineEdit* m_proxyUserEdit = nullptr;
    QLineEdit* m_proxyPassEdit = nullptr;
    QSpinBox* m_timeoutSecondsSpin = nullptr;
};

} // namespace btsearcher

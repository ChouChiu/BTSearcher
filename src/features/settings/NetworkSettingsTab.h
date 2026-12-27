// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QEvent;
class QLabel;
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

    void retranslateUi();
    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFocusWidget() const noexcept;

protected:
    void changeEvent(QEvent* event) override;

private:
    void updateProxyFieldsEnabled();

    QLabel* m_proxyTitle = nullptr;
    QLabel* m_proxyHint = nullptr;
    QLabel* m_protocolLabel = nullptr;
    QLabel* m_hostLabel = nullptr;
    QLabel* m_portLabel = nullptr;
    QLabel* m_userLabel = nullptr;
    QLabel* m_passLabel = nullptr;
    QLabel* m_timeoutTitle = nullptr;
    QLabel* m_timeoutLabel = nullptr;

    QCheckBox* m_proxyEnabledCheck = nullptr;
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyHostEdit = nullptr;
    QSpinBox* m_proxyPortSpin = nullptr;
    QLineEdit* m_proxyUserEdit = nullptr;
    QLineEdit* m_proxyPassEdit = nullptr;
    QSpinBox* m_timeoutSecondsSpin = nullptr;
};

} // namespace btsearcher

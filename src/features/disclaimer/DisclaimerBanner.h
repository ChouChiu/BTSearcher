// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QFrame>

class QEvent;
class QLabel;
class QPaintEvent;
class QPushButton;

namespace btsearcher {

class DisclaimerBanner : public QFrame {
    Q_OBJECT

public:
    explicit DisclaimerBanner(QWidget* parent = nullptr);

    void retranslateUi();

signals:
    void detailsRequested();

protected:
    void changeEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateNativePalette();
    void updateIcons();

    QLabel* m_iconLabel = nullptr;
    QLabel* m_textLabel = nullptr;
    QPushButton* m_detailsButton = nullptr;
    bool m_updatingPalette = false;
};

} // namespace btsearcher

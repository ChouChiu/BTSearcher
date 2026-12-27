// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

class QApplication;
class QWidget;

namespace btsearcher {

class AccessibilityHelper : public QObject {
    Q_OBJECT

public:
    static void installKeyboardFocusRing(QApplication& app);
    static void announce(QWidget* widget, const QString& message);
    static void configureWidget(QWidget* widget, const QString& accessibleName,
                                const QString& accessibleDescription = {});
    static void configureAppBarButtons(QWidget* window);

    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    explicit AccessibilityHelper(QObject* parent = nullptr);

    bool m_keyboardNavigationActive = false;
};

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AccessibilityHelper.h"

#include <QAccessible>
#include <QAccessibleEvent>
#include <QApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QPainter>
#include <QPen>
#include <QPointer>
#include <QRectF>
#include <QWidget>

#include <ElaTheme.h>

namespace btsearcher {
namespace {

class FocusRingOverlay final : public QWidget {
public:
    explicit FocusRingOverlay(QWidget* parentWindow) : QWidget(parentWindow) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

    void syncToTarget(QWidget* target, bool visible) {
        if (!visible || target == nullptr || !target->isVisible() || target->isWindow() ||
            target->focusPolicy() == Qt::NoFocus || target->width() < 12 || target->height() < 12) {
            hide();
            return;
        }
        if (target->inherits("QLineEdit") || target->inherits("QAbstractSpinBox") || target->inherits("QComboBox")) {
            hide();
            return;
        }
        for (const QWidget* ancestor = target; ancestor != nullptr; ancestor = ancestor->parentWidget()) {
            if (ancestor->inherits("ElaAppBar") || ancestor->inherits("QAbstractSpinBox") ||
                ancestor->inherits("QComboBox")) {
                hide();
                return;
            }
        }
        QWidget* topWin = target->window();
        if (topWin == nullptr) {
            hide();
            return;
        }
        if (parentWidget() != topWin) {
            setParent(topWin);
        }
        const QPoint topLeft = target->mapTo(topWin, QPoint(0, 0));
        setGeometry(QRect(topLeft, target->size()).adjusted(-2, -2, 2, 2));
        raise();
        show();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor ring = ElaThemeColor(eTheme->getThemeMode(), PrimaryNormal);
        painter.setPen(QPen(ring, 2.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 6.0, 6.0);
    }
};

QPointer<FocusRingOverlay>& sharedOverlay() {
    static QPointer<FocusRingOverlay> overlay;
    return overlay;
}

void updateFocusOverlay(QWidget* target, bool keyboardActive) {
    if (!keyboardActive || target == nullptr || target->window() == nullptr) {
        if (sharedOverlay()) {
            sharedOverlay()->hide();
        }
        return;
    }
    if (!sharedOverlay()) {
        sharedOverlay() = new FocusRingOverlay(target->window());
    }
    sharedOverlay()->syncToTarget(target, true);
}

} // namespace

AccessibilityHelper::AccessibilityHelper(QObject* parent) : QObject(parent) {}

void AccessibilityHelper::installKeyboardFocusRing(QApplication& app) {
    static AccessibilityHelper* instance = nullptr;
    if (instance == nullptr) {
        instance = new AccessibilityHelper(&app);
        app.installEventFilter(instance);
        QObject::connect(&app, &QApplication::focusChanged, instance,
                         [](QWidget*, QWidget* now) { updateFocusOverlay(now, instance->m_keyboardNavigationActive); });
    }
}

void AccessibilityHelper::announce(QWidget* widget, const QString& message) {
    if (widget == nullptr || message.trimmed().isEmpty()) {
        return;
    }
    widget->setAccessibleDescription(message);
    if (QAccessible::isActive()) {
        QAccessibleEvent event(widget, QAccessible::DescriptionChanged);
        QAccessible::updateAccessibility(&event);
    }
}

void AccessibilityHelper::configureWidget(QWidget* widget, const QString& accessibleName,
                                          const QString& accessibleDescription) {
    if (widget == nullptr) {
        return;
    }
    if (!accessibleName.isEmpty()) {
        widget->setAccessibleName(accessibleName);
    }
    if (!accessibleDescription.isEmpty()) {
        widget->setAccessibleDescription(accessibleDescription);
    }
}

bool AccessibilityHelper::eventFilter(QObject* watched, QEvent* event) {
    if (event == nullptr) {
        return QObject::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::KeyPress:
        m_keyboardNavigationActive = true;
        break;
    case QEvent::MouseButtonPress:
        if (m_keyboardNavigationActive) {
            m_keyboardNavigationActive = false;
            updateFocusOverlay(nullptr, false);
        }
        break;
    case QEvent::FocusIn: {
        const auto* focusEvent = static_cast<const QFocusEvent*>(event);
        const Qt::FocusReason reason = focusEvent->reason();
        if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason) {
            m_keyboardNavigationActive = true;
        } else if (reason == Qt::MouseFocusReason) {
            m_keyboardNavigationActive = false;
        }
        updateFocusOverlay(qobject_cast<QWidget*>(watched), m_keyboardNavigationActive);
        break;
    }
    case QEvent::Resize:
    case QEvent::Move:
        if (m_keyboardNavigationActive) {
            if (QWidget* focused = QApplication::focusWidget(); focused != nullptr && watched == focused) {
                updateFocusOverlay(focused, true);
            }
        }
        break;
    default:
        break;
    }

    return QObject::eventFilter(watched, event);
}

} // namespace btsearcher

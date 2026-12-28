// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AccessibilityHelper.h"

#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QPainter>
#include <QPen>
#include <QPointer>
#include <QRectF>
#include <QScrollArea>
#include <QWidget>

#include <ElaAppBar.h>
#include <ElaIconButton.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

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
        if (target->inherits("QLineEdit") || target->inherits("QAbstractSpinBox") || target->inherits("QComboBox") ||
            target->inherits("QTabBar")) {
            hide();
            return;
        }
        for (const QWidget* ancestor = target; ancestor != nullptr; ancestor = ancestor->parentWidget()) {
            if (ancestor->inherits("QAbstractSpinBox") || ancestor->inherits("QComboBox")) {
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

        QRect targetRect(target->mapTo(topWin, QPoint(0, 0)), target->size());
        for (const QWidget* ancestor = target->parentWidget(); ancestor != nullptr && ancestor != topWin;
             ancestor = ancestor->parentWidget()) {
            if (const auto* scroll = qobject_cast<const QAbstractScrollArea*>(ancestor);
                scroll != nullptr && scroll->viewport() != nullptr) {
                const QWidget* vp = scroll->viewport();
                const QRect vpRect(vp->mapTo(topWin, QPoint(0, 0)), vp->size());
                targetRect = targetRect.intersected(vpRect);
                if (!targetRect.isValid() || targetRect.width() < 8 || targetRect.height() < 8) {
                    hide();
                    return;
                }
            }
        }

        const QRect ringRect = targetRect.adjusted(-2, -2, 2, 2).intersected(topWin->rect());
        if (!ringRect.isValid()) {
            hide();
            return;
        }
        setGeometry(ringRect);
        raise();
        show();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
        const QColor ring = focusRingColor(dark);
        const qreal penWidth = isSystemHighContrast() ? 2.5 : 2.0;
        painter.setPen(QPen(ring, penWidth));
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

bool isRelatedToFocusedWidget(const QObject* watched, const QWidget* focused) {
    if (watched == nullptr || focused == nullptr) {
        return false;
    }
    if (watched == focused) {
        return true;
    }
    const auto* w = qobject_cast<const QWidget*>(watched);
    if (w == nullptr || w->window() != focused->window()) {
        return false;
    }
    return w == focused->window() || w->isAncestorOf(focused) || w->inherits("QSplitter") || w->inherits("QScrollBar");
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
    announceAccessibility(widget, message);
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

void AccessibilityHelper::configureAppBarButtons(QWidget* window) {
    if (window == nullptr) {
        return;
    }
    auto* appBar = window->findChild<ElaAppBar*>();
    if (appBar == nullptr) {
        return;
    }

    const auto applyName = [](QAbstractButton* btn, const QString& name) {
        if (btn == nullptr || name.isEmpty()) {
            return;
        }
        btn->setAccessibleName(name);
        if (btn->toolTip().isEmpty()) {
            btn->setToolTip(name);
        }
    };

    for (auto* iconBtn : appBar->findChildren<ElaIconButton*>()) {
        if (iconBtn->getAwesome() == ElaIconType::Xmark) {
            applyName(iconBtn, QApplication::translate("btsearcher::AccessibilityHelper", "Close window"));
        }
    }

    for (auto* toolBtn : appBar->findChildren<ElaToolButton*>()) {
        const QVariant iconVar = toolBtn->property("ElaIconType");
        if (!iconVar.isValid()) {
            continue;
        }
        const auto icon = static_cast<ElaIconType::IconName>(iconVar.toInt());
        switch (icon) {
        case ElaIconType::Bars:
            applyName(toolBtn, QApplication::translate("btsearcher::AccessibilityHelper", "Toggle navigation menu"));
            break;
        case ElaIconType::MoonStars:
        case ElaIconType::Moon:
        case ElaIconType::SunBright:
        case ElaIconType::Sun:
            applyName(toolBtn, QApplication::translate("btsearcher::AccessibilityHelper", "Toggle theme"));
            break;
        case ElaIconType::Dash:
        case ElaIconType::Minus:
            applyName(toolBtn, QApplication::translate("btsearcher::AccessibilityHelper", "Minimize window"));
            break;
        case ElaIconType::Square:
            applyName(toolBtn,
                      QApplication::translate("btsearcher::AccessibilityHelper", "Maximize or restore window"));
            break;
        default:
            break;
        }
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
    case QEvent::LayoutRequest:
    case QEvent::Wheel:
    case QEvent::Show:
    case QEvent::Hide:
        if (m_keyboardNavigationActive) {
            if (QWidget* focused = QApplication::focusWidget();
                focused != nullptr && isRelatedToFocusedWidget(watched, focused)) {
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

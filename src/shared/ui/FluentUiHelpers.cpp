// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/ui/FluentUiHelpers.h"

#include "shared/ui/UiThemeHelpers.h"

#include <QAccessible>
#include <QAccessibleAnnouncementEvent>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFocusEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QHeaderView>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QRectF>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>

#include <ElaIcon.h>
#include <ElaScrollBar.h>
#include <ElaTableViewStyle.h>
#include <ElaTheme.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace btsearcher {
namespace {

class FluentTabBar final : public QTabBar {
public:
    explicit FluentTabBar(QWidget* parent = nullptr) : QTabBar(parent) {
        setExpanding(false);
        setDrawBase(false);
        setUsesScrollButtons(true);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
    }

protected:
    [[nodiscard]] QSize tabSizeHint(int index) const override {
        QFont boldFont = font();
        boldFont.setWeight(QFont::DemiBold);
        const QFontMetricsF fm(boldFont);
        const int textW = static_cast<int>(std::ceil(fm.horizontalAdvance(tabText(index))));
        const int tabH = std::max(36, static_cast<int>(std::ceil(fm.height())) + 16);
        return {textW + 32, tabH};
    }

    void focusInEvent(QFocusEvent* event) override {
        QTabBar::focusInEvent(event);
        update();
    }

    void focusOutEvent(QFocusEvent* event) override {
        QTabBar::focusOutEvent(event);
        update();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        const int hovered = tabAt(event->pos());
        if (hovered != m_hoverIndex) {
            m_hoverIndex = hovered;
            update();
        }
        QTabBar::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        if (m_hoverIndex != -1) {
            m_hoverIndex = -1;
            update();
        }
        QTabBar::leaveEvent(event);
    }

    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
        const bool dark = (mode == ElaThemeType::Dark);
        const QColor hairline = accessibleBorderColor(dark);
        const QColor accent = ElaThemeColor(mode, PrimaryNormal);
        const QColor hoverFill = ElaThemeColor(mode, BasicHoverAlpha);
        const QColor activeText = ElaThemeColor(mode, BasicText);
        const QColor mutedText = mutedTableTextColor(dark);
        const QColor disabledText = ElaThemeColor(mode, BasicTextDisable);

        // Full-width subtle bottom hairline across the tab bar
        painter.setPen(hairline);
        painter.drawLine(0, height() - 1, width() - 1, height() - 1);

        const bool barFocused = hasFocus();

        for (int i = 0; i < count(); ++i) {
            const QRect r = tabRect(i);
            if (!r.isValid()) {
                continue;
            }
            const bool selected = (i == currentIndex());
            const bool hovered = (i == m_hoverIndex);
            const bool enabled = isTabEnabled(i);

            const QRectF pillRect = QRectF(r).adjusted(2.0, 3.0, -2.0, -5.0);
            painter.setPen(Qt::NoPen);
            if (selected) {
                QColor fill = hoverFill;
                fill.setAlpha(hovered ? fill.alpha() : static_cast<int>(fill.alpha() * 0.65));
                painter.setBrush(fill);
                painter.drawRoundedRect(pillRect, 6.0, 6.0);
            } else if (hovered && enabled) {
                painter.setBrush(hoverFill);
                painter.drawRoundedRect(pillRect, 6.0, 6.0);
            }

            if (barFocused && selected) {
                painter.setPen(QPen(accent, 2.0));
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(pillRect.adjusted(1.0, 1.0, -1.0, -1.0), 6.0, 6.0);
            }

            QFont labelFont = font();
            labelFont.setWeight(selected ? QFont::DemiBold : QFont::Normal);
            painter.setFont(labelFont);
            QColor labelColor = mutedText;
            if (!enabled) {
                labelColor = disabledText;
            } else if (selected || hovered) {
                labelColor = activeText;
            }
            painter.setPen(labelColor);
            painter.drawText(r.adjusted(8, 0, -8, -2), Qt::AlignCenter | Qt::TextSingleLine, tabText(i));

            if (selected) {
                const qreal textW = QFontMetricsF(labelFont).horizontalAdvance(tabText(i));
                const qreal barW = std::clamp(textW + 6.0, 22.0, std::max(22.0, pillRect.width() - 12.0));
                const QRectF barRect(pillRect.center().x() - barW / 2.0, height() - 3.5, barW, 3.0);
                painter.setPen(Qt::NoPen);
                painter.setBrush(accent);
                painter.drawRoundedRect(barRect, 1.5, 1.5);
            }
        }
    }

private:
    int m_hoverIndex = -1;
};

class LanguageChangeCallbackFilter final : public QObject {
public:
    LanguageChangeCallbackFilter(QObject* parent, std::function<void()> onLanguageChange)
        : QObject(parent), m_callback(std::move(onLanguageChange)) {}

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event != nullptr && event->type() == QEvent::LanguageChange && m_callback) {
            m_callback();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    std::function<void()> m_callback;
};

class TableHoverSyncFilter final : public QObject {
public:
    TableHoverSyncFilter(QTableWidget* table, ElaTableViewStyle* tableStyle)
        : QObject(table), m_table(table), m_style(tableStyle) {}

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (m_table == nullptr || m_style == nullptr || watched != m_table->viewport()) {
            return false;
        }
        if (event->type() == QEvent::MouseMove) {
            const auto* me = static_cast<const QMouseEvent*>(event);
            const int row = m_table->indexAt(me->pos()).row();
            if (m_style->getCurrentHoverRow() != row) {
                m_style->setCurrentHoverRow(row);
                m_table->viewport()->update();
            }
        } else if ((event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) &&
                   m_style->getCurrentHoverRow() != -1) {
            m_style->setCurrentHoverRow(-1);
            m_table->viewport()->update();
        }
        return false;
    }

private:
    QTableWidget* m_table = nullptr;
    ElaTableViewStyle* m_style = nullptr;
};

} // namespace

FluentCardFrame::FluentCardFrame(QWidget* parent, int cornerRadius, bool elevatedSurface)
    : QFrame(parent), m_cornerRadius(cornerRadius), m_elevatedSurface(elevatedSurface) {
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground, false);
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
}

void FluentCardFrame::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);

    QColor fill;
    if (isSystemHighContrast()) {
        fill = m_elevatedSurface ? palette().color(QPalette::Base) : palette().color(QPalette::Window);
    } else if (m_elevatedSurface) {
        fill = dark ? QColor(39, 39, 43) : QColor(255, 255, 255);
    } else {
        fill = ElaThemeColor(mode, BasicBaseAlpha);
    }
    const QColor border = accessibleBorderColor(dark);

    const QRectF cardRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setBrush(fill);
    painter.setPen(QPen(border, 1.0));
    painter.drawRoundedRect(cardRect, static_cast<qreal>(m_cornerRadius), static_cast<qreal>(m_cornerRadius));
}

FluentTabWidget::FluentTabWidget(QWidget* parent) : QTabWidget(parent) {
    setTabBar(new FluentTabBar(this));
    setDocumentMode(true);
    setStyleSheet(QStringLiteral("QTabWidget::pane { border: none; background: transparent; }"));
}

void applyFluentTableWidgetStyle(QTableWidget* table, int defaultRowHeight) {
    if (table == nullptr) {
        return;
    }
    table->setMouseTracking(true);
    table->viewport()->setMouseTracking(true);
    table->setShowGrid(false);
    table->setAlternatingRowColors(true);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setVerticalScrollBar(new ElaScrollBar(table));
    table->setHorizontalScrollBar(new ElaScrollBar(table));
    table->setStyleSheet(QStringLiteral("QTableWidget{background-color:transparent;}"
                                        "QHeaderView{background-color:transparent;border:0px;}"));
    auto* tableStyle = new ElaTableViewStyle(table->style());
    tableStyle->setParent(table);
    table->setStyle(tableStyle);
    if (QHeaderView* hh = table->horizontalHeader(); hh != nullptr) {
        hh->setStyle(tableStyle);
    }
    if (QHeaderView* vh = table->verticalHeader(); vh != nullptr) {
        vh->setVisible(false);
        vh->setDefaultSectionSize(std::max(defaultRowHeight, table->fontMetrics().height() + 14));
    }
    table->viewport()->installEventFilter(new TableHoverSyncFilter(table, tableStyle));
}

QAction* attachLineEditLeadingIcon(QLineEdit* edit, ElaIconType::IconName icon, int iconSize) {
    if (edit == nullptr) {
        return nullptr;
    }
    QAction* act = edit->addAction(
        ElaIcon::getInstance()->getElaIcon(icon, iconSize, ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus)),
        QLineEdit::LeadingPosition);
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, act, [act, icon, iconSize](ElaThemeType::ThemeMode mode) {
        act->setIcon(ElaIcon::getInstance()->getElaIcon(icon, iconSize, ElaThemeColor(mode, BasicTextNoFocus)));
    });
    return act;
}

QAction* attachLineEditClearAction(QLineEdit* edit, int iconSize) {
    if (edit == nullptr) {
        return nullptr;
    }
    QAction* act =
        edit->addAction(ElaIcon::getInstance()->getElaIcon(ElaIconType::Xmark, iconSize,
                                                           ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus)),
                        QLineEdit::TrailingPosition);
    act->setVisible(!edit->text().isEmpty());
    auto updateTooltip = [act]() { act->setToolTip(QApplication::translate("btsearcher::SearchBarWidget", "Clear")); };
    updateTooltip();
    edit->installEventFilter(new LanguageChangeCallbackFilter(act, updateTooltip));
    QObject::connect(act, &QAction::triggered, edit, &QLineEdit::clear);
    QObject::connect(edit, &QLineEdit::textChanged, act,
                     [act](const QString& text) { act->setVisible(!text.isEmpty()); });
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, act, [act, iconSize](ElaThemeType::ThemeMode mode) {
        act->setIcon(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::Xmark, iconSize, ElaThemeColor(mode, BasicTextNoFocus)));
    });
    return act;
}

QAction* attachPasswordRevealAction(QLineEdit* edit, int iconSize, const QString& tooltip) {
    if (edit == nullptr) {
        return nullptr;
    }
    QAction* toggle =
        edit->addAction(ElaIcon::getInstance()->getElaIcon(ElaIconType::Eye, iconSize,
                                                           ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus)),
                        QLineEdit::TrailingPosition);
    toggle->setCheckable(true);

    const bool usePasswordTooltip =
        !tooltip.isEmpty() &&
        (tooltip == QLatin1String("Show or hide password") ||
         tooltip == QApplication::translate("btsearcher::NetworkSettingsTab", "Show or hide password"));
    const bool useDefaultKeyTooltip = tooltip.isEmpty();

    auto updateTooltip = [toggle, tooltip, usePasswordTooltip, useDefaultKeyTooltip]() {
        if (useDefaultKeyTooltip) {
            toggle->setToolTip(QApplication::translate("btsearcher::MetadataSettingsTab", "Show or hide key"));
        } else if (usePasswordTooltip) {
            toggle->setToolTip(QApplication::translate("btsearcher::NetworkSettingsTab", "Show or hide password"));
        } else {
            toggle->setToolTip(tooltip);
        }
    };
    updateTooltip();
    edit->installEventFilter(new LanguageChangeCallbackFilter(toggle, updateTooltip));

    auto refreshIcon = [toggle, iconSize](ElaThemeType::ThemeMode mode) {
        const auto glyph = toggle->isChecked() ? ElaIconType::EyeSlash : ElaIconType::Eye;
        toggle->setIcon(ElaIcon::getInstance()->getElaIcon(glyph, iconSize, ElaThemeColor(mode, BasicTextNoFocus)));
    };
    QObject::connect(toggle, &QAction::toggled, edit, [edit, refreshIcon](bool visible) {
        edit->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        refreshIcon(eTheme->getThemeMode());
    });
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, toggle, refreshIcon);
    return toggle;
}

void announceAccessibility(QWidget* widget, const QString& message) {
    if (widget == nullptr || message.trimmed().isEmpty()) {
        return;
    }
    if (QAccessible::isActive()) {
        QAccessibleAnnouncementEvent event(widget, message);
        event.setPoliteness(QAccessible::AnnouncementPoliteness::Polite);
        QAccessible::updateAccessibility(&event);
    }
}

} // namespace btsearcher

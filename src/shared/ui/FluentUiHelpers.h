// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QFrame>
#include <QString>
#include <QTabWidget>

#include <ElaWidgetToolsDef.h>

class QAction;
class QLineEdit;
class QTableWidget;

namespace btsearcher {

class FluentCardFrame final : public QFrame {
    Q_OBJECT

public:
    explicit FluentCardFrame(QWidget* parent = nullptr, int cornerRadius = 8, bool elevatedSurface = false);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int m_cornerRadius = 8;
    bool m_elevatedSurface = false;
};

class FluentTabWidget final : public QTabWidget {
    Q_OBJECT

public:
    explicit FluentTabWidget(QWidget* parent = nullptr);
};

void applyFluentTableWidgetStyle(QTableWidget* table, int defaultRowHeight = 36);
QAction* attachLineEditLeadingIcon(QLineEdit* edit, ElaIconType::IconName icon, int iconSize = 13);
QAction* attachLineEditClearAction(QLineEdit* edit, int iconSize = 12);
QAction* attachPasswordRevealAction(QLineEdit* edit, int iconSize = 14, const QString& tooltip = {});
void announceAccessibility(QWidget* widget, const QString& message);

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/UiStateStore.h"

#include <QSettings>
#include <QStringList>

#include <memory>

namespace btsearcher {
namespace {

std::unique_ptr<QSettings> makeUiQSettings(const QString& customIniPath) {
    if (!customIniPath.trimmed().isEmpty()) {
        return std::make_unique<QSettings>(customIniPath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("BTSearcher"),
                                       QStringLiteral("BTSearcher"));
}

} // namespace

UiStateStore::UiStateStore(QString customIniPath) : m_customIniPath(std::move(customIniPath)) {}

UiStateSnapshot UiStateStore::load() const {
    auto qs = makeUiQSettings(m_customIniPath);
    UiStateSnapshot state;
    qs->beginGroup(QStringLiteral("ui"));
    state.windowGeometry = qs->value(QStringLiteral("windowGeometry")).toByteArray();
    state.splitterState = qs->value(QStringLiteral("splitterState")).toByteArray();
    state.filterBarVisible = qs->value(QStringLiteral("filterBarVisible"), true).toBool();
    state.filterBarExpanded = qs->value(QStringLiteral("filterBarExpanded"), false).toBool();
    state.detailPanelVisible = qs->value(QStringLiteral("detailPanelVisible"), true).toBool();
    state.groupedViewEnabled = qs->value(QStringLiteral("groupedViewEnabled"), false).toBool();

    const QString widthsStr = qs->value(QStringLiteral("tableColumnWidths")).toString().trimmed();
    if (!widthsStr.isEmpty()) {
        for (const QString& part : widthsStr.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            bool ok = false;
            const int w = part.trimmed().toInt(&ok);
            if (ok && w >= 24 && w <= 2000) {
                state.tableColumnWidths.append(w);
            }
        }
    }
    qs->endGroup();
    return state;
}

void UiStateStore::save(const UiStateSnapshot& state) const {
    auto qs = makeUiQSettings(m_customIniPath);
    qs->beginGroup(QStringLiteral("ui"));
    if (!state.windowGeometry.isEmpty()) {
        qs->setValue(QStringLiteral("windowGeometry"), state.windowGeometry);
    }
    if (!state.splitterState.isEmpty()) {
        qs->setValue(QStringLiteral("splitterState"), state.splitterState);
    }
    qs->setValue(QStringLiteral("filterBarVisible"), state.filterBarVisible);
    qs->setValue(QStringLiteral("filterBarExpanded"), state.filterBarExpanded);
    qs->setValue(QStringLiteral("detailPanelVisible"), state.detailPanelVisible);
    qs->setValue(QStringLiteral("groupedViewEnabled"), state.groupedViewEnabled);

    QStringList widthParts;
    widthParts.reserve(state.tableColumnWidths.size());
    for (int w : state.tableColumnWidths) {
        widthParts.append(QString::number(w));
    }
    qs->setValue(QStringLiteral("tableColumnWidths"), widthParts.join(QLatin1Char(',')));
    qs->endGroup();
    qs->sync();
}

} // namespace btsearcher

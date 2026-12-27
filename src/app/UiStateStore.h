// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace btsearcher {

struct UiStateSnapshot {
    QByteArray windowGeometry;
    QByteArray splitterState;
    QList<int> tableColumnWidths;
    bool filterBarVisible = true;
    bool filterBarExpanded = false;
    bool detailPanelVisible = true;
    bool groupedViewEnabled = false;
};

class UiStateStore {
public:
    explicit UiStateStore(QString customIniPath = {});

    [[nodiscard]] UiStateSnapshot load() const;
    void save(const UiStateSnapshot& state) const;

private:
    QString m_customIniPath;
};

} // namespace btsearcher

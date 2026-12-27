// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QDialog>
#include <QList>
#include <QString>

namespace btsearcher {

struct SiteStatusRow {
    QString siteName;
    QString status;
    bool isError = false;
};

class SiteStatusDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SiteStatusDialog(const QList<SiteStatusRow>& rows, bool showSettingsAction, QWidget* parent = nullptr);

signals:
    void openSettingsRequested();
};

} // namespace btsearcher

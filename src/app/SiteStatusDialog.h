// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QList>
#include <QString>

#include <ElaDialog.h>

namespace btsearcher {

struct SiteStatusRow {
    QString providerId;
    QString siteName;
    QString status;
    bool isError = false;
};

class SiteStatusDialog : public ElaDialog {
    Q_OBJECT

public:
    explicit SiteStatusDialog(const QList<SiteStatusRow>& rows, bool showSettingsAction = true,
                              QWidget* parent = nullptr);

signals:
    void openSettingsRequested();
};

} // namespace btsearcher

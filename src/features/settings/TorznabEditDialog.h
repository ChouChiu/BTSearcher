// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QString>

#include <ElaDialog.h>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;

namespace btsearcher {

class TorznabEditDialog final : public ElaDialog {
    Q_OBJECT

public:
    TorznabEditDialog(SiteConfig initialSite, QString title, QWidget* parent = nullptr);

    [[nodiscard]] SiteConfig editedSite() const;
    [[nodiscard]] static bool edit(QWidget* parent, SiteConfig& site, const QString& title);

private:
    void onSaveClicked();

    SiteConfig m_site;
    QString m_title;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_urlEdit = nullptr;
    QLineEdit* m_keyEdit = nullptr;
    QComboBox* m_proxyCombo = nullptr;
    QCheckBox* m_enabledCheck = nullptr;
    QPushButton* m_cancelButton = nullptr;
    QPushButton* m_saveButton = nullptr;
};

} // namespace btsearcher

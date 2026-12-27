// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QDialog>

namespace btsearcher {

class ShortcutsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ShortcutsDialog(QWidget* parent = nullptr);
};

} // namespace btsearcher

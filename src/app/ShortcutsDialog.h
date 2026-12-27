// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <ElaDialog.h>

namespace btsearcher {

class ShortcutsDialog : public ElaDialog {
    Q_OBJECT

public:
    explicit ShortcutsDialog(QWidget* parent = nullptr);
};

} // namespace btsearcher

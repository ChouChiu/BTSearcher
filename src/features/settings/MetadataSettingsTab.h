// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;

namespace btsearcher {

class MetadataSettingsTab : public QWidget {
    Q_OBJECT

public:
    explicit MetadataSettingsTab(QWidget* parent = nullptr);

    void load(const AppSettings& settings);
    void collectInto(AppSettings& settings) const;

signals:
    void clearCacheRequested();

private:
    QLineEdit* m_tmdbKeyEdit = nullptr;
    QLineEdit* m_omdbKeyEdit = nullptr;
    QPushButton* m_clearCacheButton = nullptr;
    QLabel* m_feedbackLabel = nullptr;
};

} // namespace btsearcher

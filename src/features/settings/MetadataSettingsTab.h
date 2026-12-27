// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QWidget>

class QEvent;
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

    void retranslateUi();
    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFocusWidget() const noexcept;

signals:
    void clearCacheRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    QLabel* m_apiTitle = nullptr;
    QLabel* m_apiHint = nullptr;
    QLabel* m_tmdbLabel = nullptr;
    QLabel* m_omdbLabel = nullptr;
    QLabel* m_cacheTitle = nullptr;
    QLineEdit* m_tmdbKeyEdit = nullptr;
    QLineEdit* m_omdbKeyEdit = nullptr;
    QPushButton* m_clearCacheButton = nullptr;
    QLabel* m_feedbackLabel = nullptr;
};

} // namespace btsearcher

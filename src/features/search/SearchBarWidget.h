// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/SiteConfig.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

class QAction;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;

namespace btsearcher {

class SearchBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit SearchBarWidget(QWidget* parent = nullptr);

    void setSites(const QList<SiteConfig>& sites);
    void setQuery(const QString& query, Category category = Category::All);
    void setSearching(bool searching);
    void focusSearchInput();
    void retranslateUi();

    [[nodiscard]] QString queryText() const;
    [[nodiscard]] Category selectedCategory() const;
    [[nodiscard]] QStringList selectedProviderIds() const;

signals:
    void searchTriggered(const QString& query, Category category, const QStringList& selectedProviderIds);
    void cancelTriggered();

protected:
    void changeEvent(QEvent* event) override;

private:
    void updateMetadataBadge(const QString& text);
    void updateSitesButtonText();
    void updateActionButtonWidths();
    void updateThemeStyling();
    void rebuildCategoryCombo();
    void triggerSearch();

    QLineEdit* m_queryEdit = nullptr;
    QLabel* m_metadataBadge = nullptr;
    QComboBox* m_categoryCombo = nullptr;
    QPushButton* m_sitesButton = nullptr;
    QMenu* m_sitesMenu = nullptr;
    QAction* m_selectAllAction = nullptr;
    QAction* m_selectNoneAction = nullptr;
    QList<QAction*> m_siteActions;
    QList<SiteConfig> m_sites;
    QPushButton* m_searchButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
    bool m_searching = false;
    bool m_updatingTheme = false;
};

} // namespace btsearcher

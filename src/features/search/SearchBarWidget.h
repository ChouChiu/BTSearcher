// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/SiteConfig.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QEvent;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QVBoxLayout;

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
    [[nodiscard]] bool isSitesPopupVisible() const noexcept;
    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFocusWidget() const noexcept;

signals:
    void searchTriggered(const QString& query, Category category, const QStringList& selectedProviderIds);
    void cancelTriggered();

protected:
    void changeEvent(QEvent* event) override;

private:
    void toggleSitesPopup();
    void applySitePopupFilter();
    void updateMetadataBadge(const QString& text);
    void updateSitesButtonText();
    void updateActionButtonWidths();
    void updateControlHeights();
    void updatePopupTabOrder();
    void updateThemeStyling();
    void rebuildCategoryCombo();
    void triggerSearch();

    QLineEdit* m_queryEdit = nullptr;
    QLabel* m_metadataBadge = nullptr;
    QComboBox* m_categoryCombo = nullptr;
    QPushButton* m_sitesButton = nullptr;

    QFrame* m_sitesPopup = nullptr;
    QLineEdit* m_sitesFilterEdit = nullptr;
    QToolButton* m_selectAllButton = nullptr;
    QToolButton* m_selectNoneButton = nullptr;
    QToolButton* m_resetSitesButton = nullptr;
    QLabel* m_sitesCountLabel = nullptr;
    QVBoxLayout* m_sitesListLayout = nullptr;
    QList<QCheckBox*> m_siteChecks;
    QHash<QString, bool> m_siteDefaultEnabled;
    QList<SiteConfig> m_sites;

    QPushButton* m_searchButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
    bool m_searching = false;
    bool m_updatingTheme = false;
};

} // namespace btsearcher

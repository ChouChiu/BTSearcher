// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchBarWidget.h"

#include "features/metadata/MetadataIdParser.h"

#include <QAction>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVariant>

namespace btsearcher {

SearchBarWidget::SearchBarWidget(QWidget* parent)
    : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_queryEdit = new QLineEdit(this);
    m_queryEdit->setObjectName(QStringLiteral("searchInput"));
    m_queryEdit->setClearButtonEnabled(true);
    m_queryEdit->setMinimumHeight(34);
    layout->addWidget(m_queryEdit, 1);

    m_metadataBadge = new QLabel(this);
    m_metadataBadge->setObjectName(QStringLiteral("metadataBadge"));
    m_metadataBadge->setVisible(false);
    m_metadataBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_metadataBadge);

    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->setMinimumWidth(130);
    m_categoryCombo->setMinimumHeight(34);
    layout->addWidget(m_categoryCombo);

    m_sitesMenu = new QMenu(this);
    m_sitesButton = new QToolButton(this);
    m_sitesButton->setPopupMode(QToolButton::InstantPopup);
    m_sitesButton->setMenu(m_sitesMenu);
    m_sitesButton->setMinimumWidth(120);
    m_sitesButton->setMinimumHeight(34);
    layout->addWidget(m_sitesButton);

    m_searchButton = new QPushButton(this);
    m_searchButton->setProperty("primary", true);
    m_searchButton->setIcon(QIcon(QStringLiteral(":/icons/search.svg")));
    m_searchButton->setMinimumHeight(34);
    m_searchButton->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_searchButton);

    m_cancelButton = new QPushButton(this);
    m_cancelButton->setProperty("danger", true);
    m_cancelButton->setMinimumHeight(34);
    m_cancelButton->setCursor(Qt::PointingHandCursor);
    m_cancelButton->setVisible(false);
    layout->addWidget(m_cancelButton);

    connect(m_queryEdit, &QLineEdit::textChanged, this, &SearchBarWidget::updateMetadataBadge);
    connect(m_queryEdit, &QLineEdit::returnPressed, this, &SearchBarWidget::triggerSearch);
    connect(m_searchButton, &QPushButton::clicked, this, &SearchBarWidget::triggerSearch);
    connect(m_cancelButton, &QPushButton::clicked, this, &SearchBarWidget::cancelTriggered);

    rebuildCategoryCombo();
    retranslateUi();
}

void SearchBarWidget::setSites(const QList<SiteConfig>& sites) {
    QSet<QString> previouslyChecked;
    const bool hadPreviousSites = !m_siteActions.isEmpty();
    for (const QAction* action : m_siteActions) {
        if (action->isChecked()) {
            previouslyChecked.insert(action->data().toString());
        }
    }

    m_sites = sites;
    m_sitesMenu->clear();
    m_siteActions.clear();

    m_selectAllAction = m_sitesMenu->addAction(tr("Select All"));
    connect(m_selectAllAction, &QAction::triggered, this, [this]() {
        for (QAction* action : m_siteActions) {
            const QSignalBlocker blocker(action);
            action->setChecked(true);
        }
        updateSitesButtonText();
    });

    m_selectNoneAction = m_sitesMenu->addAction(tr("Select None"));
    connect(m_selectNoneAction, &QAction::triggered, this, [this]() {
        for (QAction* action : m_siteActions) {
            const QSignalBlocker blocker(action);
            action->setChecked(false);
        }
        updateSitesButtonText();
    });

    if (!m_sites.isEmpty()) {
        m_sitesMenu->addSeparator();
    }

    for (const SiteConfig& site : m_sites) {
        QString label = !site.displayName.trimmed().isEmpty()
            ? site.displayName.trimmed()
            : site.id;
        if (site.requiresAuth) {
            label += QStringLiteral(" ") + tr("(Auth)");
        }

        QAction* action = m_sitesMenu->addAction(label);
        action->setCheckable(true);
        action->setData(site.id);

        bool checked = site.enabled;
        if (hadPreviousSites && site.enabled) {
            checked = previouslyChecked.contains(site.id);
        }
        action->setChecked(checked);

        connect(action, &QAction::toggled, this, [this](bool) {
            updateSitesButtonText();
        });
        m_siteActions.append(action);
    }

    updateSitesButtonText();
}

void SearchBarWidget::setQuery(const QString& query, Category category) {
    m_queryEdit->setText(query);

    for (int i = 0; i < m_categoryCombo->count(); ++i) {
        if (m_categoryCombo->itemData(i).value<Category>() == category) {
            m_categoryCombo->setCurrentIndex(i);
            break;
        }
    }

    updateMetadataBadge(query);
}

void SearchBarWidget::setSearching(bool searching) {
    m_searching = searching;
    m_searchButton->setEnabled(!searching);
    m_cancelButton->setVisible(searching);
    m_cancelButton->setEnabled(searching);
}

void SearchBarWidget::focusSearchInput() {
    m_queryEdit->setFocus();
    m_queryEdit->selectAll();
}

QString SearchBarWidget::queryText() const {
    return m_queryEdit->text().trimmed();
}

Category SearchBarWidget::selectedCategory() const {
    if (m_categoryCombo->currentIndex() < 0) {
        return Category::All;
    }
    return m_categoryCombo->currentData().value<Category>();
}

QStringList SearchBarWidget::selectedProviderIds() const {
    QStringList ids;
    for (const QAction* action : m_siteActions) {
        if (action->isChecked()) {
            const QString id = action->data().toString();
            if (!id.isEmpty()) {
                ids.append(id);
            }
        }
    }
    return ids;
}

void SearchBarWidget::retranslateUi() {
    m_queryEdit->setPlaceholderText(
        tr("Search torrents, or enter IMDb (tt0137523), TMDb (tmdb:550), ISBN, or Steam App ID...")
    );
    m_categoryCombo->setToolTip(tr("Filter search by category"));
    m_sitesButton->setToolTip(tr("Choose torrent sites to search"));
    m_searchButton->setText(tr("Search"));
    m_cancelButton->setText(tr("Cancel"));

    if (m_selectAllAction != nullptr) {
        m_selectAllAction->setText(tr("Select All"));
    }
    if (m_selectNoneAction != nullptr) {
        m_selectNoneAction->setText(tr("Select None"));
    }

    const Category currentCat = selectedCategory();
    rebuildCategoryCombo();
    for (int i = 0; i < m_categoryCombo->count(); ++i) {
        if (m_categoryCombo->itemData(i).value<Category>() == currentCat) {
            m_categoryCombo->setCurrentIndex(i);
            break;
        }
    }

    for (int i = 0; i < m_siteActions.size() && i < m_sites.size(); ++i) {
        const SiteConfig& site = m_sites.at(i);
        QString label = !site.displayName.trimmed().isEmpty()
            ? site.displayName.trimmed()
            : site.id;
        if (site.requiresAuth) {
            label += QStringLiteral(" ") + tr("(Auth)");
        }
        m_siteActions.at(i)->setText(label);
    }

    updateMetadataBadge(m_queryEdit->text());
    updateSitesButtonText();
}

void SearchBarWidget::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void SearchBarWidget::updateMetadataBadge(const QString& text) {
    const ParsedMetadataId parsed = MetadataIdParser::parse(text);
    if (!parsed.isValid()) {
        m_metadataBadge->setVisible(false);
        m_metadataBadge->clear();
        return;
    }

    const QString typeLabel = MetadataIdParser::badgeText(parsed.type);
    m_metadataBadge->setText(QStringLiteral("%1: %2").arg(typeLabel, parsed.normalizedId));
    m_metadataBadge->setToolTip(
        tr("Detected %1 identifier (%2). Metadata will be resolved automatically.")
            .arg(typeLabel, parsed.normalizedId)
    );
    m_metadataBadge->setVisible(true);
}

void SearchBarWidget::updateSitesButtonText() {
    const int total = static_cast<int>(m_siteActions.size());
    int checked = 0;
    for (const QAction* action : m_siteActions) {
        if (action->isChecked()) {
            ++checked;
        }
    }

    if (total == 0) {
        m_sitesButton->setText(tr("Sites"));
    } else if (checked == total) {
        m_sitesButton->setText(tr("All Sites (%1)").arg(total));
    } else {
        m_sitesButton->setText(tr("Sites (%1/%2)").arg(checked).arg(total));
    }
}

void SearchBarWidget::rebuildCategoryCombo() {
    const QSignalBlocker blocker(m_categoryCombo);
    m_categoryCombo->clear();
    for (const Category cat : allCategories(true)) {
        m_categoryCombo->addItem(categoryDisplayName(cat), QVariant::fromValue(cat));
    }
}

void SearchBarWidget::triggerSearch() {
    const QString query = queryText();
    if (query.isEmpty()) {
        return;
    }
    emit searchTriggered(query, selectedCategory(), selectedProviderIds());
}

} // namespace btsearcher

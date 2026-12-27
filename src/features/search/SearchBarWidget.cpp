// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchBarWidget.h"

#include "features/metadata/MetadataIdParser.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QVariant>

#include <algorithm>

namespace btsearcher {

SearchBarWidget::SearchBarWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_queryEdit = new QLineEdit(this);
    m_queryEdit->setObjectName(QStringLiteral("searchInput"));
    m_queryEdit->setClearButtonEnabled(true);
    m_queryEdit->setAccessibleName(tr("Search query"));
    m_queryEdit->setAccessibleDescription(tr(
        "Enter keywords or a metadata identifier such as IMDb, TMDb, Bangumi, AniList, VNDB, ISBN, or Steam App ID"));
    layout->addWidget(m_queryEdit, 1);

    m_metadataBadge = new QLabel(this);
    m_metadataBadge->setObjectName(QStringLiteral("metadataBadge"));
    m_metadataBadge->setVisible(false);
    m_metadataBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_metadataBadge->setAccessibleName(tr("Detected metadata identifier"));
    layout->addWidget(m_metadataBadge);

    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->setMinimumWidth(115);
    m_categoryCombo->setAccessibleName(tr("Category"));
    layout->addWidget(m_categoryCombo);

    m_sitesMenu = new QMenu(this);
    m_sitesButton = new QPushButton(this);
    m_sitesButton->setMenu(m_sitesMenu);
    m_sitesButton->setAccessibleName(tr("Search sites selector"));
    layout->addWidget(m_sitesButton);

    m_searchButton = new QPushButton(this);
    m_searchButton->setDefault(true);
    m_searchButton->setAccessibleName(tr("Start search"));
    layout->addWidget(m_searchButton);

    m_cancelButton = new QPushButton(this);
    m_cancelButton->setVisible(false);
    m_cancelButton->setAccessibleName(tr("Cancel search"));
    layout->addWidget(m_cancelButton);

    setTabOrder(m_queryEdit, m_categoryCombo);
    setTabOrder(m_categoryCombo, m_sitesButton);
    setTabOrder(m_sitesButton, m_searchButton);
    setTabOrder(m_searchButton, m_cancelButton);

    connect(m_queryEdit, &QLineEdit::textChanged, this, &SearchBarWidget::updateMetadataBadge);
    connect(m_queryEdit, &QLineEdit::returnPressed, this, &SearchBarWidget::triggerSearch);
    connect(m_searchButton, &QPushButton::clicked, this, &SearchBarWidget::triggerSearch);
    connect(m_cancelButton, &QPushButton::clicked, this, &SearchBarWidget::cancelTriggered);

    rebuildCategoryCombo();
    updateThemeStyling();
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
        QString label = !site.displayName.trimmed().isEmpty() ? site.displayName.trimmed() : site.id;
        if (site.isNsfw) {
            label += QStringLiteral(" ") + tr("(NSFW)");
        }

        QAction* action = m_sitesMenu->addAction(label);
        action->setCheckable(true);
        action->setData(site.id);

        bool checked = site.enabled;
        if (hadPreviousSites && site.enabled) {
            checked = previouslyChecked.contains(site.id);
        }
        action->setChecked(checked);

        connect(action, &QAction::toggled, this, [this](bool) { updateSitesButtonText(); });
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
    m_searchButton->setVisible(!searching);
    m_cancelButton->setEnabled(searching);
    m_cancelButton->setVisible(searching);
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
    m_queryEdit->setPlaceholderText(tr("Search keywords or ID (IMDb, Bangumi, ISBN...)"));
    m_queryEdit->setAccessibleName(tr("Search query"));
    m_categoryCombo->setToolTip(tr("Filter search by category"));
    m_categoryCombo->setAccessibleName(tr("Category"));
    m_sitesButton->setAccessibleName(tr("Search sites selector"));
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
        QString label = !site.displayName.trimmed().isEmpty() ? site.displayName.trimmed() : site.id;
        if (site.isNsfw) {
            label += QStringLiteral(" ") + tr("(NSFW)");
        }
        m_siteActions.at(i)->setText(label);
    }

    updateMetadataBadge(m_queryEdit->text());
    updateSitesButtonText();
    updateActionButtonWidths();
}

void SearchBarWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateThemeStyling();
            break;
        default:
            break;
        }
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
    m_metadataBadge->setToolTip(tr("Detected %1 identifier (%2). Metadata will be resolved automatically.")
                                    .arg(typeLabel, parsed.normalizedId));
    m_metadataBadge->setVisible(true);
}

void SearchBarWidget::updateSitesButtonText() {
    const int total = static_cast<int>(m_siteActions.size());
    int checked = 0;
    QStringList selectedNames;
    for (const QAction* action : m_siteActions) {
        if (action->isChecked()) {
            ++checked;
            selectedNames.append(action->text());
        }
    }

    if (total == 0) {
        m_sitesButton->setText(tr("Sites"));
        m_sitesButton->setToolTip(tr("Choose sites to search"));
    } else if (checked == total) {
        m_sitesButton->setText(tr("All Sites"));
        m_sitesButton->setToolTip(
            tr("All %1 sites selected:\n%2").arg(total).arg(selectedNames.join(QStringLiteral(", "))));
    } else {
        m_sitesButton->setText(tr("Sites (%1/%2)").arg(checked).arg(total));
        if (selectedNames.isEmpty()) {
            m_sitesButton->setToolTip(tr("No sites selected"));
        } else {
            m_sitesButton->setToolTip(
                tr("%1/%2 sites selected:\n%3").arg(checked).arg(total).arg(selectedNames.join(QStringLiteral(", "))));
        }
    }
}

void SearchBarWidget::updateActionButtonWidths() {
    if (m_searchButton == nullptr || m_cancelButton == nullptr) {
        return;
    }
    m_searchButton->setMinimumWidth(0);
    m_cancelButton->setMinimumWidth(0);
    const int targetWidth = std::max(m_searchButton->sizeHint().width(), m_cancelButton->sizeHint().width());
    m_searchButton->setMinimumWidth(targetWidth);
    m_cancelButton->setMinimumWidth(targetWidth);
}

void SearchBarWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const QPalette pal = QApplication::palette();
    const QString bgHex = pal.color(QPalette::Highlight).name();
    const QString fgHex = pal.color(QPalette::HighlightedText).name();
    if (m_metadataBadge != nullptr) {
        m_metadataBadge->setStyleSheet(QStringLiteral("background-color: %1; color: %2; "
                                                      "border-radius: 4px; padding: 2px 7px; font-weight: 600;")
                                           .arg(bgHex, fgHex));
    }

    if (m_searchButton != nullptr) {
        m_searchButton->setIcon(
            QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))));
    }
    if (m_cancelButton != nullptr) {
        m_cancelButton->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
    }

    m_updatingTheme = false;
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

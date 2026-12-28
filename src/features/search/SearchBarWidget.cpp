// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchBarWidget.h"

#include "features/metadata/MetadataIdParser.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPen>
#include <QPointer>
#include <QRectF>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QVariant>

#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollBar.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

#include <algorithm>

namespace btsearcher {
namespace {

class SitePickerPopupFrame final : public QFrame {
public:
    explicit SitePickerPopupFrame(QWidget* parent = nullptr, QWidget* focusReturnTarget = nullptr)
        : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
          m_focusReturnTarget(focusReturnTarget) {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFrameShape(QFrame::NoFrame);
        connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
    }

protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (event != nullptr && event->key() == Qt::Key_Escape) {
            hide();
            if (m_focusReturnTarget) {
                m_focusReturnTarget->setFocus(Qt::PopupFocusReason);
            }
            event->accept();
            return;
        }
        QFrame::keyPressEvent(event);
    }

    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
        const bool dark = (mode == ElaThemeType::Dark);
        QColor fill = ElaThemeColor(mode, PopupBase);
        fill.setAlpha(255);
        const QColor border = accessibleBorderColor(dark);

        const QRectF body = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setBrush(fill);
        painter.setPen(QPen(border, 1.0));
        painter.drawRoundedRect(body, 8.0, 8.0);
    }

private:
    QPointer<QWidget> m_focusReturnTarget;
};

} // namespace

SearchBarWidget::SearchBarWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(8);

    auto* queryEdit = new ElaLineEdit(this);
    queryEdit->setIsClearButtonEnable(false);
    queryEdit->setAccessibleName(tr("Search query"));
    queryEdit->setAccessibleDescription(
        tr("Keywords or metadata ID (IMDb, TMDb, Douban, Bangumi, AniList, VNDB, TVMaze, ISBN, Steam, Deezer, "
           "Apple Music)"));
    attachLineEditLeadingIcon(queryEdit, ElaIconType::MagnifyingGlass, 13);
    attachLineEditClearAction(queryEdit, 12);
    m_queryEdit = queryEdit;
    layout->addWidget(m_queryEdit, 1);

    m_metadataBadge = new QLabel(this);
    m_metadataBadge->setObjectName(QStringLiteral("metadataBadge"));
    m_metadataBadge->setVisible(false);
    m_metadataBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_metadataBadge->setAccessibleName(tr("Detected metadata identifier"));
    layout->addWidget(m_metadataBadge);

    auto* categoryCombo = new ElaComboBox(this);
    categoryCombo->setMinimumWidth(124);
    categoryCombo->setAccessibleName(tr("Category"));
    m_categoryCombo = categoryCombo;
    layout->addWidget(m_categoryCombo);

    auto* sitesBtn = new ElaPushButton(this);
    sitesBtn->setAccessibleName(tr("Search sites selector"));
    m_sitesButton = sitesBtn;
    layout->addWidget(m_sitesButton);

    m_sitesPopup = new SitePickerPopupFrame(this, m_sitesButton);
    m_sitesPopup->setMinimumWidth(300);
    auto* popupLayout = new QVBoxLayout(m_sitesPopup);
    popupLayout->setContentsMargins(10, 10, 10, 10);
    popupLayout->setSpacing(8);

    auto* filterEdit = new ElaLineEdit(m_sitesPopup);
    filterEdit->setIsClearButtonEnable(false);
    filterEdit->setAccessibleName(tr("Filter sites"));
    attachLineEditLeadingIcon(filterEdit, ElaIconType::MagnifyingGlass, 12);
    attachLineEditClearAction(filterEdit, 11);
    m_sitesFilterEdit = filterEdit;
    popupLayout->addWidget(m_sitesFilterEdit);

    auto* actionsRow = new QHBoxLayout();
    actionsRow->setContentsMargins(0, 0, 0, 0);
    actionsRow->setSpacing(4);

    auto* selectAllBtn = new ElaToolButton(m_sitesPopup);
    selectAllBtn->setIsTransparent(true);
    m_selectAllButton = selectAllBtn;
    actionsRow->addWidget(m_selectAllButton);

    auto* selectNoneBtn = new ElaToolButton(m_sitesPopup);
    selectNoneBtn->setIsTransparent(true);
    m_selectNoneButton = selectNoneBtn;
    actionsRow->addWidget(m_selectNoneButton);

    auto* resetBtn = new ElaToolButton(m_sitesPopup);
    resetBtn->setIsTransparent(true);
    m_resetSitesButton = resetBtn;
    actionsRow->addWidget(m_resetSitesButton);

    actionsRow->addStretch(1);

    m_sitesCountLabel = new QLabel(m_sitesPopup);
    m_sitesCountLabel->setForegroundRole(QPalette::PlaceholderText);
    actionsRow->addWidget(m_sitesCountLabel);
    popupLayout->addLayout(actionsRow);

    auto* scrollArea = new QScrollArea(m_sitesPopup);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBar(new ElaScrollBar(scrollArea));
    scrollArea->viewport()->setAutoFillBackground(false);
    scrollArea->setMaximumHeight(320);

    auto* listHost = new QWidget(scrollArea);
    listHost->setAutoFillBackground(false);
    m_sitesListLayout = new QVBoxLayout(listHost);
    m_sitesListLayout->setContentsMargins(2, 2, 6, 2);
    m_sitesListLayout->setSpacing(4);
    m_sitesListLayout->addStretch(1);
    scrollArea->setWidget(listHost);
    popupLayout->addWidget(scrollArea, 1);

    auto* searchBtn = new ElaPushButton(this);
    searchBtn->setIsAccent(true);
    searchBtn->setDefault(true);
    searchBtn->setAccessibleName(tr("Start search"));
    m_searchButton = searchBtn;
    layout->addWidget(m_searchButton);

    auto* cancelBtn = new ElaPushButton(this);
    cancelBtn->setVisible(false);
    cancelBtn->setAccessibleName(tr("Cancel search"));
    m_cancelButton = cancelBtn;
    layout->addWidget(m_cancelButton);

    setTabOrder(m_queryEdit, m_categoryCombo);
    setTabOrder(m_categoryCombo, m_sitesButton);
    setTabOrder(m_sitesButton, m_searchButton);
    setTabOrder(m_searchButton, m_cancelButton);
    updatePopupTabOrder();

    connect(m_sitesButton, &QPushButton::clicked, this, &SearchBarWidget::toggleSitesPopup);
    connect(m_sitesFilterEdit, &QLineEdit::textChanged, this, &SearchBarWidget::applySitePopupFilter);
    connect(m_selectAllButton, &QToolButton::clicked, this, [this]() {
        for (QCheckBox* check : m_siteChecks) {
            if (!check->isHidden()) {
                const QSignalBlocker blocker(check);
                check->setChecked(true);
            }
        }
        updateSitesButtonText();
    });
    connect(m_selectNoneButton, &QToolButton::clicked, this, [this]() {
        for (QCheckBox* check : m_siteChecks) {
            if (!check->isHidden()) {
                const QSignalBlocker blocker(check);
                check->setChecked(false);
            }
        }
        updateSitesButtonText();
    });
    connect(m_resetSitesButton, &QToolButton::clicked, this, [this]() {
        for (QCheckBox* check : m_siteChecks) {
            const QString id = check->property("siteId").toString();
            const QSignalBlocker blocker(check);
            check->setChecked(m_siteDefaultEnabled.value(id, true));
        }
        updateSitesButtonText();
    });

    connect(m_queryEdit, &QLineEdit::textChanged, this, &SearchBarWidget::updateMetadataBadge);
    connect(m_categoryCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { updateMetadataBadge(m_queryEdit->text()); });
    connect(m_queryEdit, &QLineEdit::returnPressed, this, &SearchBarWidget::triggerSearch);
    connect(m_searchButton, &QPushButton::clicked, this, &SearchBarWidget::triggerSearch);
    connect(m_cancelButton, &QPushButton::clicked, this, &SearchBarWidget::cancelTriggered);
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { updateThemeStyling(); });

    rebuildCategoryCombo();
    updateControlHeights();
    updateThemeStyling();
    retranslateUi();
}

void SearchBarWidget::setSites(const QList<SiteConfig>& sites) {
    QSet<QString> previouslyChecked;
    const bool hadPreviousSites = !m_siteChecks.isEmpty();
    for (const QCheckBox* check : m_siteChecks) {
        if (check->isChecked()) {
            previouslyChecked.insert(check->property("siteId").toString());
        }
    }

    m_sites = sites;
    m_siteDefaultEnabled.clear();
    for (QCheckBox* check : m_siteChecks) {
        m_sitesListLayout->removeWidget(check);
        check->deleteLater();
    }
    m_siteChecks.clear();

    const int checkMinHeight = std::max(26, fontMetrics().height() + 8);
    for (const SiteConfig& site : m_sites) {
        QString label = localizedSiteDisplayName(site.id, site.displayName);
        if (site.isNsfw) {
            label += QStringLiteral(" ") + tr("(NSFW)");
        }

        auto* check = new ElaCheckBox(label, m_sitesPopup);
        check->setProperty("siteId", site.id);
        check->setMinimumHeight(checkMinHeight);
        m_siteDefaultEnabled.insert(site.id, site.enabled);

        bool checked = site.enabled;
        if (hadPreviousSites && site.enabled) {
            checked = previouslyChecked.contains(site.id);
        }
        check->setChecked(checked);

        connect(check, &QCheckBox::toggled, this, [this](bool) { updateSitesButtonText(); });
        m_sitesListLayout->insertWidget(std::max(0, m_sitesListLayout->count() - 1), check);
        m_siteChecks.append(check);
    }

    updatePopupTabOrder();
    applySitePopupFilter();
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
    const bool searchHadFocus = m_searchButton->hasFocus();
    const bool cancelHadFocus = m_cancelButton->hasFocus();
    m_searching = searching;
    m_searchButton->setEnabled(!searching);
    m_searchButton->setVisible(!searching);
    m_cancelButton->setEnabled(searching);
    m_cancelButton->setVisible(searching);
    if (searching && searchHadFocus) {
        m_cancelButton->setFocus();
    } else if (!searching && cancelHadFocus) {
        m_searchButton->setFocus();
    }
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
    for (const QCheckBox* check : m_siteChecks) {
        if (check->isChecked()) {
            const QString id = check->property("siteId").toString();
            if (!id.isEmpty()) {
                ids.append(id);
            }
        }
    }
    return ids;
}

bool SearchBarWidget::isSitesPopupVisible() const noexcept {
    return m_sitesPopup != nullptr && m_sitesPopup->isVisible();
}

QWidget* SearchBarWidget::firstFocusWidget() const noexcept {
    return m_queryEdit;
}

QWidget* SearchBarWidget::lastFocusWidget() const noexcept {
    return m_searching ? static_cast<QWidget*>(m_cancelButton) : static_cast<QWidget*>(m_searchButton);
}

void SearchBarWidget::retranslateUi() {
    m_queryEdit->setPlaceholderText(tr("Search keywords, URL, or ID (e.g. tt0137523, bgm:554779, 978...)"));
    m_queryEdit->setAccessibleName(tr("Search query"));
    m_categoryCombo->setToolTip(tr("Filter search by category"));
    m_categoryCombo->setAccessibleName(tr("Category"));
    m_sitesButton->setAccessibleName(tr("Search sites selector"));
    m_searchButton->setText(tr("Search"));
    m_searchButton->setAccessibleName(tr("Start search"));
    m_cancelButton->setText(tr("Cancel"));
    m_cancelButton->setAccessibleName(tr("Cancel search"));

    if (m_sitesFilterEdit != nullptr) {
        m_sitesFilterEdit->setPlaceholderText(tr("Filter sites..."));
        m_sitesFilterEdit->setAccessibleName(tr("Filter sites"));
    }
    if (m_selectAllButton != nullptr) {
        m_selectAllButton->setText(tr("Select All"));
        m_selectAllButton->setAccessibleName(tr("Select all visible sites"));
    }
    if (m_selectNoneButton != nullptr) {
        m_selectNoneButton->setText(tr("Select None"));
        m_selectNoneButton->setAccessibleName(tr("Deselect all visible sites"));
    }
    if (m_resetSitesButton != nullptr) {
        m_resetSitesButton->setText(tr("Defaults"));
        m_resetSitesButton->setAccessibleName(tr("Restore default site selection"));
    }

    const Category currentCat = selectedCategory();
    rebuildCategoryCombo();
    for (int i = 0; i < m_categoryCombo->count(); ++i) {
        if (m_categoryCombo->itemData(i).value<Category>() == currentCat) {
            m_categoryCombo->setCurrentIndex(i);
            break;
        }
    }

    for (int i = 0; i < m_siteChecks.size() && i < m_sites.size(); ++i) {
        const SiteConfig& site = m_sites.at(i);
        QString label = localizedSiteDisplayName(site.id, site.displayName);
        if (site.isNsfw) {
            label += QStringLiteral(" ") + tr("(NSFW)");
        }
        m_siteChecks.at(i)->setText(label);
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
        case QEvent::FontChange:
            updateControlHeights();
            updateActionButtonWidths();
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

void SearchBarWidget::toggleSitesPopup() {
    if (m_sitesPopup == nullptr || m_sitesButton == nullptr) {
        return;
    }
    if (m_sitesPopup->isVisible()) {
        m_sitesPopup->hide();
        m_sitesButton->setFocus();
        return;
    }

    m_sitesFilterEdit->clear();
    m_sitesPopup->adjustSize();

    const int actionsMinWidth = m_selectAllButton->sizeHint().width() + m_selectNoneButton->sizeHint().width() +
                                m_resetSitesButton->sizeHint().width() + m_sitesCountLabel->sizeHint().width() + 48;
    int maxCheckWidth = 0;
    for (const QCheckBox* check : m_siteChecks) {
        maxCheckWidth = std::max(maxCheckWidth, check->sizeHint().width() + 44);
    }
    const int desiredWidth = std::clamp(std::max({300, actionsMinWidth, maxCheckWidth}), 300, 460);
    const int desiredHeight = std::clamp(m_sitesPopup->sizeHint().height(), 160, 410);
    m_sitesPopup->resize(desiredWidth, desiredHeight);

    const QPoint btnBottomLeft = m_sitesButton->mapToGlobal(QPoint(0, m_sitesButton->height() + 4));
    const QPoint btnTopLeft = m_sitesButton->mapToGlobal(QPoint(0, 0));
    QPoint pos(btnBottomLeft.x() + m_sitesButton->width() - m_sitesPopup->width(), btnBottomLeft.y());

    if (QScreen* screen = QGuiApplication::screenAt(btnBottomLeft); screen != nullptr) {
        const QRect avail = screen->availableGeometry().adjusted(6, 6, -6, -6);
        pos.setX(std::clamp(pos.x(), avail.left(), std::max(avail.left(), avail.right() - m_sitesPopup->width())));
        if (pos.y() + m_sitesPopup->height() > avail.bottom() &&
            btnTopLeft.y() - m_sitesPopup->height() >= avail.top()) {
            pos.setY(btnTopLeft.y() - m_sitesPopup->height() - 4);
        }
    }

    m_sitesPopup->move(pos);
    m_sitesPopup->show();
    m_sitesFilterEdit->setFocus();
}

void SearchBarWidget::applySitePopupFilter() {
    if (m_sitesFilterEdit == nullptr) {
        return;
    }
    const QString needle = m_sitesFilterEdit->text().trimmed();
    for (int i = 0; i < m_siteChecks.size() && i < m_sites.size(); ++i) {
        QCheckBox* check = m_siteChecks.at(i);
        const SiteConfig& site = m_sites.at(i);
        const bool match = needle.isEmpty() || check->text().contains(needle, Qt::CaseInsensitive) ||
                           site.displayName.contains(needle, Qt::CaseInsensitive) ||
                           site.id.contains(needle, Qt::CaseInsensitive);
        check->setVisible(match);
    }
}

void SearchBarWidget::updateMetadataBadge(const QString& text) {
    const ParsedMetadataId parsed = MetadataIdParser::parse(text, selectedCategory());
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
    const int total = static_cast<int>(m_siteChecks.size());
    int checked = 0;
    QStringList selectedNames;
    for (const QCheckBox* check : m_siteChecks) {
        if (check->isChecked()) {
            ++checked;
            selectedNames.append(check->text());
        }
    }

    if (m_sitesCountLabel != nullptr) {
        m_sitesCountLabel->setText(QStringLiteral("%1/%2").arg(checked).arg(total));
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

void SearchBarWidget::updateControlHeights() {
    const int baseLineH = fontMetrics().height();
    const int buttonLineH = m_sitesButton != nullptr ? m_sitesButton->fontMetrics().height() : baseLineH;
    const int mainH = std::max({36, baseLineH + 14, buttonLineH + 14});
    const int popupFilterH = std::max(32, baseLineH + 12);
    const int popupBtnH = std::max(28, baseLineH + 10);

    m_queryEdit->setFixedHeight(mainH);
    m_categoryCombo->setFixedHeight(mainH);
    m_sitesButton->setFixedHeight(mainH);
    m_searchButton->setFixedHeight(mainH);
    m_cancelButton->setFixedHeight(mainH);

    m_sitesFilterEdit->setFixedHeight(popupFilterH);
    m_selectAllButton->setMinimumHeight(popupBtnH);
    m_selectNoneButton->setMinimumHeight(popupBtnH);
    m_resetSitesButton->setMinimumHeight(popupBtnH);

    for (QCheckBox* check : m_siteChecks) {
        check->setMinimumHeight(popupBtnH);
    }
}

void SearchBarWidget::updatePopupTabOrder() {
    if (m_sitesFilterEdit == nullptr || m_selectAllButton == nullptr || m_selectNoneButton == nullptr ||
        m_resetSitesButton == nullptr) {
        return;
    }
    QWidget::setTabOrder(m_sitesFilterEdit, m_selectAllButton);
    QWidget::setTabOrder(m_selectAllButton, m_selectNoneButton);
    QWidget::setTabOrder(m_selectNoneButton, m_resetSitesButton);
    QWidget* prev = m_resetSitesButton;
    for (QCheckBox* check : m_siteChecks) {
        QWidget::setTabOrder(prev, check);
        prev = check;
    }
}

void SearchBarWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const QColor accentBg = ElaThemeColor(mode, PrimaryNormal);
    const QColor accentFg = ElaThemeColor(mode, BasicTextInvert);
    const QColor textFg = ElaThemeColor(mode, BasicText);

    if (m_metadataBadge != nullptr) {
        m_metadataBadge->setStyleSheet(QStringLiteral("background-color: %1; color: %2; "
                                                      "border-radius: 6px; padding: 3px 8px; font-weight: 600;")
                                           .arg(accentBg.name(), accentFg.name()));
    }

    if (m_sitesButton != nullptr) {
        m_sitesButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Globe, 14, textFg));
    }
    if (m_searchButton != nullptr) {
        m_searchButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::MagnifyingGlass, 15, accentFg));
    }
    if (m_cancelButton != nullptr) {
        m_cancelButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Xmark, 15, textFg));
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

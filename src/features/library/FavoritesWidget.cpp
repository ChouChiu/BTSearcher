// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/FavoritesWidget.h"

#include "shared/ui/FluentDialogs.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QPalette>
#include <QShortcut>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaMenu.h>
#include <ElaPushButton.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

namespace btsearcher {
namespace {

enum FavoriteColumn {
    ColTitle = 0,
    ColSite,
    ColVersion,
    ColSize,
    ColSeeders,
    ColRating,
    ColVideoQuality,
    ColAudioQuality,
    ColNote,
    ColSavedAt,
    ColCount
};

constexpr int kResultIdRole = Qt::UserRole;
constexpr int kSortKeyRole = Qt::UserRole + 1;

class NumericSortItem : public QTableWidgetItem {
public:
    NumericSortItem(const QString& text, double sortKey) : QTableWidgetItem(text) { setData(kSortKeyRole, sortKey); }

    bool operator<(const QTableWidgetItem& other) const override {
        const QVariant lhs = data(kSortKeyRole);
        const QVariant rhs = other.data(kSortKeyRole);
        if (lhs.isValid() && rhs.isValid()) {
            return lhs.toDouble() < rhs.toDouble();
        }
        return QTableWidgetItem::operator<(other);
    }
};

class Int64SortItem : public QTableWidgetItem {
public:
    Int64SortItem(const QString& text, qint64 sortKey) : QTableWidgetItem(text) { setData(kSortKeyRole, sortKey); }

    bool operator<(const QTableWidgetItem& other) const override {
        const QVariant lhs = data(kSortKeyRole);
        const QVariant rhs = other.data(kSortKeyRole);
        if (lhs.isValid() && rhs.isValid()) {
            return lhs.toLongLong() < rhs.toLongLong();
        }
        return QTableWidgetItem::operator<(other);
    }
};

bool hasMagnetOrHash(const TorrentResult& item) {
    return !item.magnetUri.trimmed().isEmpty() || !item.infoHash.trimmed().isEmpty();
}

bool matchesFilterText(const TorrentResult& item, const QString& needle) {
    if (needle.isEmpty()) {
        return true;
    }
    return item.title.contains(needle, Qt::CaseInsensitive) ||
           localizedSiteDisplayName(item.providerId, item.providerName).contains(needle, Qt::CaseInsensitive) ||
           item.providerName.contains(needle, Qt::CaseInsensitive) ||
           item.providerId.contains(needle, Qt::CaseInsensitive) ||
           item.version.contains(needle, Qt::CaseInsensitive) ||
           item.videoQuality.contains(needle, Qt::CaseInsensitive) ||
           item.audioQuality.contains(needle, Qt::CaseInsensitive) ||
           item.favoriteNote.contains(needle, Qt::CaseInsensitive) ||
           item.imdbId.contains(needle, Qt::CaseInsensitive) || item.tmdbId.contains(needle, Qt::CaseInsensitive);
}

void applyMutedPalette(QLabel* label) {
    if (label == nullptr) {
        return;
    }
    QPalette pal = QApplication::palette();
    const QColor muted = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
    pal.setColor(QPalette::Active, QPalette::WindowText, muted);
    pal.setColor(QPalette::Inactive, QPalette::WindowText, muted);
    label->setPalette(pal);
}

} // namespace

FavoritesWidget::FavoritesWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 12);
    rootLayout->setSpacing(10);

    auto* toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(6);

    auto* filterEdit = new ElaLineEdit(this);
    filterEdit->setIsClearButtonEnable(false);
    filterEdit->setMinimumWidth(220);
    filterEdit->setMaximumWidth(340);
    m_filterIconAction = attachLineEditLeadingIcon(filterEdit, ElaIconType::MagnifyingGlass, 13);
    attachLineEditClearAction(filterEdit, 12);
    m_filterEdit = filterEdit;
    toolbarLayout->addWidget(m_filterEdit);

    toolbarLayout->addSpacing(4);

    auto* copyMagnetBtn = new ElaToolButton(this);
    copyMagnetBtn->setIsTransparent(true);
    copyMagnetBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_copyMagnetButton = copyMagnetBtn;
    toolbarLayout->addWidget(m_copyMagnetButton);

    auto* openClientBtn = new ElaToolButton(this);
    openClientBtn->setIsTransparent(true);
    openClientBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_openClientButton = openClientBtn;
    toolbarLayout->addWidget(m_openClientButton);

    auto* moreBtn = new ElaToolButton(this);
    moreBtn->setIsTransparent(true);
    moreBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    moreBtn->setPopupMode(QToolButton::InstantPopup);
    auto* moreMenu = new ElaMenu(moreBtn);
    m_moreMenu = moreMenu;
    m_downloadTorrentAction = moreMenu->addElaIconAction(ElaIconType::ArrowDownToLine, QString());
    m_openDetailAction = moreMenu->addElaIconAction(ElaIconType::Globe, QString());
    moreMenu->addSeparator();
    m_editNoteAction = moreMenu->addElaIconAction(ElaIconType::PenToSquare, QString());
    moreBtn->setMenu(moreMenu);
    m_moreButton = moreBtn;
    toolbarLayout->addWidget(m_moreButton);

    auto* columnsBtn = new ElaToolButton(this);
    columnsBtn->setIsTransparent(true);
    columnsBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    columnsBtn->setPopupMode(QToolButton::InstantPopup);
    auto* columnsMenu = new ElaMenu(columnsBtn);
    m_columnsMenu = columnsMenu;
    columnsBtn->setMenu(columnsMenu);
    m_columnsButton = columnsBtn;
    toolbarLayout->addWidget(m_columnsButton);

    auto* removeBtn = new ElaToolButton(this);
    removeBtn->setIsTransparent(true);
    removeBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_removeButton = removeBtn;
    toolbarLayout->addWidget(m_removeButton);

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        updatePaletteStyles();
        updateIcons();
    });

    toolbarLayout->addStretch(1);

    m_countLabel = new QLabel(this);
    toolbarLayout->addWidget(m_countLabel);
    rootLayout->addLayout(toolbarLayout);

    m_contentStack = new QStackedWidget(this);

    m_table = new QTableWidget(0, ColCount, m_contentStack);
    applyFluentTableWidgetStyle(m_table, qMax(36, fontMetrics().height() + 14));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSortingEnabled(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setMinimumSectionSize(44);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(ColTitle, QHeaderView::Stretch);
    m_table->setColumnWidth(ColSite, 88);
    m_table->setColumnWidth(ColVersion, 70);
    m_table->setColumnHidden(ColVersion, true);
    m_table->setColumnWidth(ColSize, 74);
    m_table->setColumnWidth(ColSeeders, 64);
    m_table->setColumnWidth(ColRating, 54);
    m_table->setColumnWidth(ColVideoQuality, 84);
    m_table->setColumnWidth(ColAudioQuality, 80);
    m_table->setColumnHidden(ColAudioQuality, true);
    m_table->setColumnWidth(ColNote, 130);
    m_table->setColumnHidden(ColNote, true);
    m_table->setColumnWidth(ColSavedAt, 116);
    m_table->installEventFilter(this);
    m_contentStack->addWidget(m_table);

    m_emptyPage = new QWidget(m_contentStack);
    auto* emptyLayout = new QVBoxLayout(m_emptyPage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setSpacing(10);

    m_emptyIconLabel = new QLabel(m_emptyPage);
    m_emptyIconLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyIconLabel, 0, Qt::AlignCenter);

    auto* emptyTitle = new ElaText(m_emptyPage);
    emptyTitle->setTextPixelSize(16);
    emptyTitle->setIsBold(true);
    emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitleLabel = emptyTitle;
    emptyLayout->addWidget(m_emptyTitleLabel);

    m_emptyHintLabel = new QLabel(m_emptyPage);
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setWordWrap(true);
    m_emptyHintLabel->setMaximumWidth(400);
    emptyLayout->addWidget(m_emptyHintLabel, 0, Qt::AlignCenter);

    auto* resetFilterBtn = new ElaPushButton(m_emptyPage);
    resetFilterBtn->setVisible(false);
    m_emptyResetFilterButton = resetFilterBtn;
    emptyLayout->addWidget(m_emptyResetFilterButton, 0, Qt::AlignCenter);

    m_contentStack->addWidget(m_emptyPage);

    rootLayout->addWidget(m_contentStack, 1);

    QWidget::setTabOrder(m_filterEdit, m_copyMagnetButton);
    QWidget::setTabOrder(m_copyMagnetButton, m_openClientButton);
    QWidget::setTabOrder(m_openClientButton, m_moreButton);
    QWidget::setTabOrder(m_moreButton, m_columnsButton);
    QWidget::setTabOrder(m_columnsButton, m_removeButton);
    QWidget::setTabOrder(m_removeButton, m_table);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &FavoritesWidget::applyFilter);
    connect(m_emptyResetFilterButton, &QPushButton::clicked, this, [this]() {
        m_filterEdit->clear();
        m_table->setFocus();
    });
    connect(m_columnsMenu, &QMenu::aboutToShow, this, &FavoritesWidget::rebuildColumnsMenu);
    connect(m_table->horizontalHeader(), &QWidget::customContextMenuRequested, this,
            &FavoritesWidget::showHeaderColumnsMenu);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &FavoritesWidget::updateActionStates);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*column*/) {
        if (row >= 0) {
            m_table->selectRow(row);
            activateSelectedFavorite();
        }
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &FavoritesWidget::showContextMenu);

    connect(m_copyMagnetButton, &QToolButton::clicked, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit copyMagnetRequested(*item);
        }
    });
    connect(m_openClientButton, &QToolButton::clicked, this, &FavoritesWidget::activateSelectedFavorite);
    connect(m_downloadTorrentAction, &QAction::triggered, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit downloadTorrentRequested(*item);
        }
    });
    connect(m_openDetailAction, &QAction::triggered, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit openDetailUrlRequested(*item);
        }
    });
    connect(m_editNoteAction, &QAction::triggered, this, &FavoritesWidget::editSelectedNote);
    connect(m_removeButton, &QToolButton::clicked, this, &FavoritesWidget::removeSelectedFavorite);

    auto* copyShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+C")), m_table);
    copyShortcut->setContext(Qt::WidgetShortcut);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit copyMagnetRequested(*item);
        }
    });
    auto* returnShortcut = new QShortcut(QKeySequence(Qt::Key_Return), m_table);
    returnShortcut->setContext(Qt::WidgetShortcut);
    connect(returnShortcut, &QShortcut::activated, this, &FavoritesWidget::activateSelectedFavorite);
    auto* enterShortcut = new QShortcut(QKeySequence(Qt::Key_Enter), m_table);
    enterShortcut->setContext(Qt::WidgetShortcut);
    connect(enterShortcut, &QShortcut::activated, this, &FavoritesWidget::activateSelectedFavorite);
    auto* menuShortcut = new QShortcut(QKeySequence(QStringLiteral("Shift+F10")), m_table);
    menuShortcut->setContext(Qt::WidgetShortcut);
    connect(menuShortcut, &QShortcut::activated, this, &FavoritesWidget::openFocusedContextMenu);
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &FavoritesWidget::removeSelectedFavorite);

    updateIcons();
    updatePaletteStyles();
    retranslateUi();
    refresh();
}

void FavoritesWidget::focusFilterInput() {
    if (m_filterEdit != nullptr) {
        m_filterEdit->setFocus(Qt::ShortcutFocusReason);
        m_filterEdit->selectAll();
    }
}

void FavoritesWidget::refresh() {
    m_allFavorites = m_repo.listFavorites();
    m_favoritesById.clear();
    m_favoritesById.reserve(m_allFavorites.size());
    for (const TorrentResult& item : m_allFavorites) {
        m_favoritesById.insert(item.id, item);
    }

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    const QColor mutedColor = mutedTableTextColor(dark);
    const QString dash = emDash();

    const bool sortingWasEnabled = m_table->isSortingEnabled();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_allFavorites.size()));

    for (int row = 0; row < m_allFavorites.size(); ++row) {
        const TorrentResult& item = m_allFavorites.at(row);

        auto* titleItem = new QTableWidgetItem(item.title);
        titleItem->setData(kResultIdRole, item.id);
        titleItem->setToolTip(item.title);
        titleItem->setData(Qt::AccessibleTextRole, item.title);

        const QString siteText = localizedSiteDisplayName(item.providerId, item.providerName);
        auto* siteItem = new QTableWidgetItem(siteText.isEmpty() ? dash : siteText);
        siteItem->setForeground(mutedColor);
        siteItem->setData(Qt::AccessibleTextRole, siteText.isEmpty() ? tr("Unknown site") : siteText);

        auto* versionItem = new QTableWidgetItem(item.version.isEmpty() ? dash : item.version);
        if (item.version.isEmpty()) {
            versionItem->setForeground(mutedColor);
        }
        versionItem->setData(Qt::AccessibleTextRole, item.version.isEmpty() ? tr("Not available") : item.version);

        const QString sizeText = item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : dash;
        auto* sizeItem = new Int64SortItem(sizeText, item.sizeBytes);
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (item.sizeBytes < 0) {
            sizeItem->setForeground(mutedColor);
        }
        sizeItem->setData(Qt::AccessibleTextRole, item.sizeBytes >= 0 ? sizeText : tr("Unknown size"));

        const QString seedersText = item.seeders >= 0 ? QString::number(item.seeders) : dash;
        auto* seedersItem = new Int64SortItem(seedersText, item.seeders);
        seedersItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        seedersItem->setForeground(seederStatusColor(item.seeders, dark));
        seedersItem->setData(Qt::AccessibleTextRole,
                             item.seeders >= 0 ? tr("%1 seeders").arg(item.seeders) : tr("Unknown seeders"));

        const QString ratingText =
            item.rating >= 0.0 ? QStringLiteral("\u2605 %1").arg(QString::number(item.rating, 'f', 1)) : dash;
        auto* ratingItem = new NumericSortItem(ratingText, item.rating);
        ratingItem->setTextAlignment(Qt::AlignCenter);
        ratingItem->setForeground(item.rating >= 0.0 ? ratingAccentColor(dark) : mutedColor);
        ratingItem->setData(Qt::AccessibleTextRole, item.rating >= 0.0
                                                        ? tr("Rating %1").arg(QString::number(item.rating, 'f', 1))
                                                        : tr("Unrated"));

        auto* videoItem = new QTableWidgetItem(item.videoQuality.isEmpty() ? dash : item.videoQuality);
        if (item.videoQuality.isEmpty()) {
            videoItem->setForeground(mutedColor);
        }
        videoItem->setData(Qt::AccessibleTextRole,
                           item.videoQuality.isEmpty() ? tr("Not available") : item.videoQuality);

        auto* audioItem = new QTableWidgetItem(item.audioQuality.isEmpty() ? dash : item.audioQuality);
        if (item.audioQuality.isEmpty()) {
            audioItem->setForeground(mutedColor);
        }
        audioItem->setData(Qt::AccessibleTextRole,
                           item.audioQuality.isEmpty() ? tr("Not available") : item.audioQuality);

        auto* noteItem = new QTableWidgetItem(item.favoriteNote.isEmpty() ? dash : item.favoriteNote);
        noteItem->setToolTip(item.favoriteNote);
        if (item.favoriteNote.isEmpty()) {
            noteItem->setForeground(mutedColor);
        }
        noteItem->setData(Qt::AccessibleTextRole, item.favoriteNote.isEmpty() ? tr("No note") : item.favoriteNote);

        const QString savedAtText =
            item.savedAt.isValid() ? item.savedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : dash;
        const qint64 savedAtKey = item.savedAt.isValid() ? item.savedAt.toMSecsSinceEpoch() : 0;
        auto* savedAtItem = new Int64SortItem(savedAtText, savedAtKey);
        savedAtItem->setForeground(mutedColor);
        savedAtItem->setData(Qt::AccessibleTextRole,
                             item.savedAt.isValid() ? tr("Saved %1").arg(savedAtText) : tr("Unknown time"));

        m_table->setItem(row, ColTitle, titleItem);
        m_table->setItem(row, ColSite, siteItem);
        m_table->setItem(row, ColVersion, versionItem);
        m_table->setItem(row, ColSize, sizeItem);
        m_table->setItem(row, ColSeeders, seedersItem);
        m_table->setItem(row, ColRating, ratingItem);
        m_table->setItem(row, ColVideoQuality, videoItem);
        m_table->setItem(row, ColAudioQuality, audioItem);
        m_table->setItem(row, ColNote, noteItem);
        m_table->setItem(row, ColSavedAt, savedAtItem);
    }

    m_table->setSortingEnabled(sortingWasEnabled);
    applyFilter();
    updateActionStates();
}

void FavoritesWidget::retranslateUi() {
    m_filterEdit->setPlaceholderText(tr("Filter favorites..."));
    m_filterEdit->setAccessibleName(tr("Filter favorites"));
    m_copyMagnetButton->setText(tr("Copy Magnet"));
    m_copyMagnetButton->setAccessibleName(tr("Copy magnet link for selected favorite"));
    m_openClientButton->setText(tr("Open in BT Client"));
    m_openClientButton->setAccessibleName(tr("Open selected favorite in BitTorrent client"));
    m_moreButton->setText(tr("More"));
    m_moreButton->setAccessibleName(tr("More favorite actions"));
    m_columnsButton->setText(tr("Columns"));
    m_columnsButton->setAccessibleName(tr("Toggle visible columns"));
    m_columnsButton->setToolTip(tr("Show or hide table columns"));
    m_downloadTorrentAction->setText(tr("Download .torrent"));
    m_openDetailAction->setText(tr("Open Source Webpage"));
    m_editNoteAction->setText(tr("Edit Note"));
    m_removeButton->setToolTip(tr("Remove"));
    m_removeButton->setAccessibleName(tr("Remove selected favorite"));
    m_emptyResetFilterButton->setText(tr("Reset Filter"));
    m_emptyResetFilterButton->setAccessibleName(tr("Reset favorites filter"));

    m_table->setAccessibleName(tr("Favorites list"));
    m_table->setHorizontalHeaderLabels({tr("Title"), tr("Site"), tr("Version"), tr("Size"), tr("Seeders"), tr("Rating"),
                                        tr("Video Quality"), tr("Audio Quality"), tr("Note"), tr("Saved At")});

    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* titleItem = m_table->item(row, ColTitle);
        QTableWidgetItem* siteItem = m_table->item(row, ColSite);
        if (titleItem == nullptr || siteItem == nullptr) {
            continue;
        }
        const QString id = titleItem->data(kResultIdRole).toString();
        if (const auto it = m_favoritesById.constFind(id); it != m_favoritesById.constEnd()) {
            const QString siteText = localizedSiteDisplayName(it.value().providerId, it.value().providerName);
            siteItem->setText(siteText.isEmpty() ? emDash() : siteText);
            siteItem->setData(Qt::AccessibleTextRole, siteText.isEmpty() ? tr("Unknown site") : siteText);
        }
    }

    updateCountAndEmptyState();
}

bool FavoritesWidget::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_table && event != nullptr && event->type() == QEvent::KeyPress) {
        const auto* ke = static_cast<const QKeyEvent*>(event);
        if (ke->matches(QKeySequence::Copy)) {
            if (const auto item = selectedFavorite(); item.has_value()) {
                emit copyMagnetRequested(*item);
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FavoritesWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateIcons();
            updatePaletteStyles();
            break;
        case QEvent::FontChange:
            m_table->verticalHeader()->setDefaultSectionSize(qMax(36, fontMetrics().height() + 14));
            break;
        default:
            break;
        }
    }
    QWidget::changeEvent(event);
}

std::optional<TorrentResult> FavoritesWidget::selectedFavorite() const {
    const int row = m_table->currentRow();
    if (row < 0 || m_table->isRowHidden(row)) {
        return std::nullopt;
    }
    const QTableWidgetItem* titleItem = m_table->item(row, ColTitle);
    if (titleItem == nullptr) {
        return std::nullopt;
    }
    const QString id = titleItem->data(kResultIdRole).toString();
    const auto it = m_favoritesById.constFind(id);
    if (it == m_favoritesById.constEnd()) {
        return std::nullopt;
    }
    return it.value();
}

void FavoritesWidget::activateSelectedFavorite() {
    if (const auto item = selectedFavorite(); item.has_value() && hasMagnetOrHash(*item)) {
        emit openClientRequested(*item);
    }
}

void FavoritesWidget::applyFilter() {
    const QString needle = m_filterEdit->text().trimmed();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* titleItem = m_table->item(row, ColTitle);
        if (titleItem == nullptr) {
            m_table->setRowHidden(row, true);
            continue;
        }
        const QString id = titleItem->data(kResultIdRole).toString();
        const auto it = m_favoritesById.constFind(id);
        const bool visible = (it != m_favoritesById.constEnd()) && matchesFilterText(it.value(), needle);
        m_table->setRowHidden(row, !visible);
    }
    updateCountAndEmptyState();
    updateActionStates();
    if (!needle.isEmpty()) {
        announceAccessibility(m_countLabel, m_countLabel->text());
    }
}

void FavoritesWidget::rebuildColumnsMenu() {
    if (m_columnsMenu == nullptr || m_table == nullptr) {
        return;
    }
    m_columnsMenu->clear();
    QHeaderView* header = m_table->horizontalHeader();
    for (int col = 1; col < ColCount; ++col) {
        const QString title = m_table->model()->headerData(col, Qt::Horizontal).toString();
        QAction* act = m_columnsMenu->addAction(title);
        act->setCheckable(true);
        act->setChecked(!header->isSectionHidden(col));
        connect(act, &QAction::toggled, header,
                [header, col](bool checked) { header->setSectionHidden(col, !checked); });
    }
}

void FavoritesWidget::showHeaderColumnsMenu(const QPoint& pos) {
    rebuildColumnsMenu();
    if (m_columnsMenu != nullptr) {
        m_columnsMenu->exec(m_table->horizontalHeader()->mapToGlobal(pos));
    }
}

void FavoritesWidget::updateActionStates() {
    const auto item = selectedFavorite();
    const bool hasSelection = item.has_value();
    m_copyMagnetButton->setEnabled(hasSelection && hasMagnetOrHash(*item));
    m_openClientButton->setEnabled(hasSelection && hasMagnetOrHash(*item));
    m_moreButton->setEnabled(hasSelection);
    m_downloadTorrentAction->setEnabled(hasSelection && !item->torrentDownloadUrl.trimmed().isEmpty());
    m_openDetailAction->setEnabled(hasSelection && !item->detailUrl.trimmed().isEmpty());
    m_editNoteAction->setEnabled(hasSelection);
    m_removeButton->setEnabled(hasSelection);
}

void FavoritesWidget::updateCountAndEmptyState() {
    int visibleCount = 0;
    const int totalCount = m_table->rowCount();
    for (int row = 0; row < totalCount; ++row) {
        if (!m_table->isRowHidden(row)) {
            ++visibleCount;
        }
    }

    m_countLabel->setVisible(totalCount > 0);
    if (visibleCount == totalCount) {
        m_countLabel->setText(tr("%n favorite(s)", "", totalCount));
    } else {
        m_countLabel->setText(tr("%1 of %2 favorites").arg(visibleCount).arg(totalCount));
    }

    if (visibleCount > 0) {
        m_contentStack->setCurrentWidget(m_table);
    } else {
        const bool isFilteredEmpty = (totalCount > 0);
        m_emptyTitleLabel->setText(isFilteredEmpty ? tr("No matching favorites") : tr("No favorites yet"));
        if (m_emptyHintLabel != nullptr) {
            m_emptyHintLabel->setText(isFilteredEmpty
                                          ? tr("Try clearing or shortening your filter keyword.")
                                          : tr("Star any search result (Ctrl+D) to save it here with optional notes."));
        }
        m_emptyResetFilterButton->setVisible(isFilteredEmpty);
        m_contentStack->setCurrentWidget(m_emptyPage);
    }
}

void FavoritesWidget::updateIcons() {
    if (auto* btn = qobject_cast<ElaToolButton*>(m_copyMagnetButton)) {
        btn->setElaIcon(ElaIconType::Magnet);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_openClientButton)) {
        btn->setElaIcon(ElaIconType::ArrowUpRightFromSquare);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_moreButton)) {
        btn->setElaIcon(ElaIconType::Ellipsis);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_columnsButton)) {
        btn->setElaIcon(ElaIconType::TableColumns);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_removeButton)) {
        btn->setElaIcon(ElaIconType::Trash);
    }
    if (m_emptyIconLabel != nullptr) {
        const QColor muted = mutedTableTextColor(eTheme->getThemeMode() == ElaThemeType::Dark);
        m_emptyIconLabel->setPixmap(ElaIcon::getInstance()->getElaIcon(ElaIconType::Star, 34, muted).pixmap(34, 34));
    }
}

void FavoritesWidget::updatePaletteStyles() {
    if (m_updatingPalette) {
        return;
    }
    m_updatingPalette = true;
    applyMutedPalette(m_countLabel);
    applyMutedPalette(m_emptyHintLabel);
    m_updatingPalette = false;
}

void FavoritesWidget::editSelectedNote() {
    const auto item = selectedFavorite();
    if (!item.has_value()) {
        return;
    }

    const auto newNote = promptText(this, tr("Edit Favorite Note"), tr("Note for \"%1\":").arg(item->title),
                                    item->favoriteNote, tr("Optional note..."), tr("Save"), tr("Cancel"));
    if (!newNote.has_value()) {
        return;
    }

    if (auto res = m_repo.updateFavoriteNote(item->id, *newNote); !res.has_value()) {
        const QString msg = tr("Failed to update note: %1").arg(res.error());
        showErrorToast(this, tr("Favorites"), msg);
        announceAccessibility(this, msg);
        return;
    }

    refresh();
}

void FavoritesWidget::removeSelectedFavorite() {
    const auto item = selectedFavorite();
    if (!item.has_value()) {
        return;
    }

    const int currentRow = m_table->currentRow();
    QString nextSelectId;
    for (int r = currentRow + 1; r < m_table->rowCount(); ++r) {
        if (!m_table->isRowHidden(r)) {
            if (const QTableWidgetItem* t = m_table->item(r, ColTitle); t != nullptr) {
                nextSelectId = t->data(kResultIdRole).toString();
                break;
            }
        }
    }
    if (nextSelectId.isEmpty()) {
        for (int r = currentRow - 1; r >= 0; --r) {
            if (!m_table->isRowHidden(r)) {
                if (const QTableWidgetItem* t = m_table->item(r, ColTitle); t != nullptr) {
                    nextSelectId = t->data(kResultIdRole).toString();
                    break;
                }
            }
        }
    }

    if (auto res = m_repo.removeFavorite(item->id); !res.has_value()) {
        const QString msg = tr("Failed to remove favorite: %1").arg(res.error());
        showErrorToast(this, tr("Favorites"), msg);
        announceAccessibility(this, msg);
        return;
    }

    const QString removedId = item->id;
    refresh();
    if (!nextSelectId.isEmpty()) {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (!m_table->isRowHidden(r)) {
                if (const QTableWidgetItem* t = m_table->item(r, ColTitle);
                    t != nullptr && t->data(kResultIdRole).toString() == nextSelectId) {
                    m_table->selectRow(r);
                    m_table->setCurrentCell(r, ColTitle);
                    break;
                }
            }
        }
    }
    emit favoriteRemoved(removedId);
}

void FavoritesWidget::showContextMenu(const QPoint& pos) {
    const QTableWidgetItem* clickedItem = m_table->itemAt(pos);
    if (clickedItem != nullptr) {
        m_table->selectRow(clickedItem->row());
    }

    const auto item = selectedFavorite();
    if (!item.has_value()) {
        return;
    }

    ElaMenu menu(this);

    QAction* copyMagnetAction = menu.addElaIconAction(ElaIconType::Magnet, tr("Copy Magnet"));
    copyMagnetAction->setEnabled(hasMagnetOrHash(*item));
    connect(copyMagnetAction, &QAction::triggered, this,
            [this, selected = *item]() { emit copyMagnetRequested(selected); });

    QAction* openClientAction = menu.addElaIconAction(ElaIconType::ArrowUpRightFromSquare, tr("Open in BT Client"));
    openClientAction->setEnabled(hasMagnetOrHash(*item));
    connect(openClientAction, &QAction::triggered, this,
            [this, selected = *item]() { emit openClientRequested(selected); });

    QAction* downloadTorrentAction = menu.addElaIconAction(ElaIconType::ArrowDownToLine, tr("Download .torrent"));
    downloadTorrentAction->setEnabled(!item->torrentDownloadUrl.trimmed().isEmpty());
    connect(downloadTorrentAction, &QAction::triggered, this,
            [this, selected = *item]() { emit downloadTorrentRequested(selected); });

    QAction* openDetailAction = menu.addElaIconAction(ElaIconType::Globe, tr("Open Source Webpage"));
    openDetailAction->setEnabled(!item->detailUrl.trimmed().isEmpty());
    connect(openDetailAction, &QAction::triggered, this,
            [this, selected = *item]() { emit openDetailUrlRequested(selected); });

    menu.addSeparator();

    QAction* editNoteAction = menu.addElaIconAction(ElaIconType::PenToSquare, tr("Edit Note"));
    connect(editNoteAction, &QAction::triggered, this, &FavoritesWidget::editSelectedNote);

    QAction* removeAction = menu.addElaIconAction(ElaIconType::Trash, tr("Remove"));
    connect(removeAction, &QAction::triggered, this, &FavoritesWidget::removeSelectedFavorite);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void FavoritesWidget::openFocusedContextMenu() {
    const int row = m_table->currentRow();
    if (row < 0 || m_table->isRowHidden(row)) {
        return;
    }
    const QModelIndex idx = m_table->model()->index(row, ColTitle);
    const QPoint pos = idx.isValid() ? m_table->visualRect(idx).center() : QPoint(16, 16);
    showContextMenu(pos);
}

} // namespace btsearcher

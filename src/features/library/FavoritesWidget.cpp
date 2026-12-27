// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/FavoritesWidget.h"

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
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QRectF>
#include <QResizeEvent>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>

#include <cmath>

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
           item.providerName.contains(needle, Qt::CaseInsensitive) ||
           item.providerId.contains(needle, Qt::CaseInsensitive) ||
           item.version.contains(needle, Qt::CaseInsensitive) ||
           item.videoQuality.contains(needle, Qt::CaseInsensitive) ||
           item.audioQuality.contains(needle, Qt::CaseInsensitive) ||
           item.favoriteNote.contains(needle, Qt::CaseInsensitive) ||
           item.imdbId.contains(needle, Qt::CaseInsensitive) || item.tmdbId.contains(needle, Qt::CaseInsensitive);
}

QIcon nativeIcon(const QString& themeName, const QString& fallbackPath) {
    return QIcon::fromTheme(themeName, QIcon(fallbackPath));
}

QColor blendColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha));
}

class RoundedCardOverlay final : public QWidget {
public:
    explicit RoundedCardOverlay(QWidget* parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor windowColor = pal.color(QPalette::Window);
        const bool isDark = windowColor.lightness() < 128;
        const QColor borderColor = blendColors(windowColor, pal.color(QPalette::Mid), isDark ? 0.55 : 0.45);

        const QRectF outerRect(rect());
        const QRectF borderRect = outerRect.adjusted(0.5, 0.5, -0.5, -0.5);

        QPainterPath cornerMask;
        cornerMask.setFillRule(Qt::OddEvenFill);
        cornerMask.addRect(outerRect);
        cornerMask.addRoundedRect(borderRect, 8.0, 8.0);
        painter.fillPath(cornerMask, windowColor);

        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(borderColor, 1.0));
        painter.drawRoundedRect(borderRect, 8.0, 8.0);
    }
};

class RoundedCardFrame final : public QFrame {
public:
    explicit RoundedCardFrame(QWidget* parent = nullptr) : QFrame(parent) {
        setFrameShape(QFrame::NoFrame);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->setSpacing(0);
        m_overlay = new RoundedCardOverlay(this);
    }

    void setContentWidget(QWidget* content) {
        if (auto* box = qobject_cast<QVBoxLayout*>(layout()); box != nullptr && content != nullptr) {
            box->addWidget(content, 1);
            m_overlay->raise();
        }
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QFrame::resizeEvent(event);
        if (m_overlay != nullptr) {
            m_overlay->setGeometry(rect());
            m_overlay->raise();
        }
    }

private:
    RoundedCardOverlay* m_overlay = nullptr;
};

QColor resolveMutedTextColor(const QPalette& pal) {
    const QColor window = pal.color(QPalette::Window);
    const QColor placeholder = pal.color(QPalette::PlaceholderText);
    if (placeholder.isValid() && std::abs(placeholder.lightness() - window.lightness()) >= 35) {
        return placeholder;
    }
    const QColor text = pal.color(QPalette::WindowText);
    return QColor::fromRgbF(static_cast<float>(text.redF() * 0.55 + window.redF() * 0.45),
                            static_cast<float>(text.greenF() * 0.55 + window.greenF() * 0.45),
                            static_cast<float>(text.blueF() * 0.55 + window.blueF() * 0.45));
}

void applyMutedPalette(QLabel* label) {
    if (label == nullptr) {
        return;
    }
    const QPalette appPal = QApplication::palette();
    QPalette pal = label->palette();
    const QColor muted = resolveMutedTextColor(appPal);
    pal.setColor(QPalette::Active, QPalette::WindowText, muted);
    pal.setColor(QPalette::Inactive, QPalette::WindowText, muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, appPal.color(QPalette::Disabled, QPalette::WindowText));
    label->setPalette(pal);
}

} // namespace

FavoritesWidget::FavoritesWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(6);

    auto* toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(4);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setMinimumWidth(200);
    m_filterEdit->setMaximumWidth(320);
    m_filterEdit->setAccessibleName(tr("Filter favorites"));
    m_filterIconAction = m_filterEdit->addAction(QIcon(), QLineEdit::LeadingPosition);
    toolbarLayout->addWidget(m_filterEdit);

    toolbarLayout->addSpacing(4);

    m_copyMagnetButton = new QToolButton(this);
    m_copyMagnetButton->setAutoRaise(true);
    m_copyMagnetButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbarLayout->addWidget(m_copyMagnetButton);

    m_openClientButton = new QToolButton(this);
    m_openClientButton->setAutoRaise(true);
    m_openClientButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbarLayout->addWidget(m_openClientButton);

    m_moreButton = new QToolButton(this);
    m_moreButton->setAutoRaise(true);
    m_moreButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_moreButton->setPopupMode(QToolButton::InstantPopup);
    m_moreMenu = new QMenu(m_moreButton);
    m_downloadTorrentAction = m_moreMenu->addAction(QString());
    m_openDetailAction = m_moreMenu->addAction(QString());
    m_moreMenu->addSeparator();
    m_editNoteAction = m_moreMenu->addAction(QString());
    m_moreButton->setMenu(m_moreMenu);
    toolbarLayout->addWidget(m_moreButton);

    m_removeButton = new QToolButton(this);
    m_removeButton->setAutoRaise(true);
    m_removeButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbarLayout->addWidget(m_removeButton);

    toolbarLayout->addStretch(1);

    m_countLabel = new QLabel(this);
    toolbarLayout->addWidget(m_countLabel);
    rootLayout->addLayout(toolbarLayout);

    auto* tableCard = new RoundedCardFrame(this);
    m_contentStack = new QStackedWidget(tableCard);
    tableCard->setContentWidget(m_contentStack);

    m_table = new QTableWidget(0, ColCount, m_contentStack);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setAccessibleName(tr("Favorites list"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setSortingEnabled(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(qMax(28, fontMetrics().height() + 12));
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setMinimumSectionSize(44);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(ColTitle, QHeaderView::Stretch);
    m_table->setColumnWidth(ColSite, 92);
    m_table->setColumnWidth(ColVersion, 72);
    m_table->setColumnWidth(ColSize, 78);
    m_table->setColumnWidth(ColSeeders, 68);
    m_table->setColumnWidth(ColRating, 56);
    m_table->setColumnWidth(ColVideoQuality, 88);
    m_table->setColumnWidth(ColAudioQuality, 84);
    m_table->setColumnWidth(ColNote, 130);
    m_table->setColumnWidth(ColSavedAt, 124);
    m_contentStack->addWidget(m_table);

    m_emptyPage = new QWidget(m_contentStack);
    auto* emptyLayout = new QVBoxLayout(m_emptyPage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    m_emptyTitleLabel = new QLabel(m_emptyPage);
    m_emptyTitleLabel->setAlignment(Qt::AlignCenter);
    QFont emptyFont = m_emptyTitleLabel->font();
    emptyFont.setBold(true);
    emptyFont.setPointSize(emptyFont.pointSize() + 2);
    m_emptyTitleLabel->setFont(emptyFont);
    emptyLayout->addWidget(m_emptyTitleLabel);
    m_contentStack->addWidget(m_emptyPage);

    rootLayout->addWidget(tableCard, 1);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &FavoritesWidget::applyFilter);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &FavoritesWidget::updateActionStates);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*column*/) {
        if (row >= 0) {
            m_table->selectRow(row);
            if (const auto item = selectedFavorite(); item.has_value() && hasMagnetOrHash(*item)) {
                emit copyMagnetRequested(*item);
            }
        }
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &FavoritesWidget::showContextMenu);

    connect(m_copyMagnetButton, &QToolButton::clicked, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit copyMagnetRequested(*item);
        }
    });
    connect(m_openClientButton, &QToolButton::clicked, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit openClientRequested(*item);
        }
    });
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
    connect(returnShortcut, &QShortcut::activated, this, [this]() {
        if (const auto item = selectedFavorite(); item.has_value()) {
            emit openClientRequested(*item);
        }
    });
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &FavoritesWidget::removeSelectedFavorite);

    updateIcons();
    updatePaletteStyles();
    retranslateUi();
    refresh();
}

void FavoritesWidget::refresh() {
    m_allFavorites = m_repo.listFavorites();
    m_favoritesById.clear();
    m_favoritesById.reserve(m_allFavorites.size());
    for (const TorrentResult& item : m_allFavorites) {
        m_favoritesById.insert(item.id, item);
    }

    const bool sortingWasEnabled = m_table->isSortingEnabled();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_allFavorites.size()));

    for (int row = 0; row < m_allFavorites.size(); ++row) {
        const TorrentResult& item = m_allFavorites.at(row);

        auto* titleItem = new QTableWidgetItem(item.title);
        titleItem->setData(kResultIdRole, item.id);
        titleItem->setToolTip(item.title);

        const QString siteText = item.providerName.isEmpty() ? item.providerId : item.providerName;
        auto* siteItem = new QTableWidgetItem(siteText);
        auto* versionItem = new QTableWidgetItem(item.version);

        auto* sizeItem = new Int64SortItem(formatSizeBytes(item.sizeBytes), item.sizeBytes);
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString seedersText = item.seeders >= 0 ? QString::number(item.seeders) : QStringLiteral("-");
        auto* seedersItem = new Int64SortItem(seedersText, item.seeders);
        seedersItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString ratingText = item.rating >= 0.0 ? QString::number(item.rating, 'f', 1) : QStringLiteral("-");
        auto* ratingItem = new NumericSortItem(ratingText, item.rating);
        ratingItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* videoItem = new QTableWidgetItem(item.videoQuality);
        auto* audioItem = new QTableWidgetItem(item.audioQuality);

        auto* noteItem = new QTableWidgetItem(item.favoriteNote);
        noteItem->setToolTip(item.favoriteNote);

        const QString savedAtText = item.savedAt.isValid()
                                        ? item.savedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                        : QStringLiteral("-");
        const qint64 savedAtKey = item.savedAt.isValid() ? item.savedAt.toMSecsSinceEpoch() : 0;
        auto* savedAtItem = new Int64SortItem(savedAtText, savedAtKey);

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
    m_copyMagnetButton->setText(tr("Copy Magnet"));
    m_openClientButton->setText(tr("Open Client"));
    m_moreButton->setText(tr("More"));
    m_downloadTorrentAction->setText(tr("Download .torrent"));
    m_openDetailAction->setText(tr("Open Webpage"));
    m_editNoteAction->setText(tr("Edit Note"));
    m_removeButton->setToolTip(tr("Remove"));
    m_removeButton->setAccessibleName(tr("Remove"));

    m_table->setHorizontalHeaderLabels({tr("Title"), tr("Site"), tr("Version"), tr("Size"), tr("Seeders"), tr("Rating"),
                                        tr("Video Quality"), tr("Audio Quality"), tr("Note"), tr("Saved At")});

    updateCountAndEmptyState();
}

void FavoritesWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
            updatePaletteStyles();
            updateIcons();
            break;
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateIcons();
            updatePaletteStyles();
            break;
        case QEvent::FontChange:
            m_table->verticalHeader()->setDefaultSectionSize(qMax(28, fontMetrics().height() + 12));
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
        m_emptyTitleLabel->setText(totalCount == 0 ? tr("No favorites yet") : tr("No matching favorites"));
        m_contentStack->setCurrentWidget(m_emptyPage);
    }
}

void FavoritesWidget::updateIcons() {
    if (m_filterIconAction != nullptr) {
        m_filterIconAction->setIcon(nativeIcon(QStringLiteral("edit-find"), QStringLiteral(":/icons/search.svg")));
    }
    m_copyMagnetButton->setIcon(nativeIcon(QStringLiteral("edit-copy"), QStringLiteral(":/icons/magnet.svg")));
    m_openClientButton->setIcon(nativeIcon(QStringLiteral("document-open"), QStringLiteral(":/icons/external.svg")));
    m_moreButton->setIcon(
        QIcon::fromTheme(QStringLiteral("application-menu"), QIcon::fromTheme(QStringLiteral("overflow-menu"))));
    m_downloadTorrentAction->setIcon(nativeIcon(QStringLiteral("download"), QStringLiteral(":/icons/download.svg")));
    m_openDetailAction->setIcon(
        nativeIcon(QStringLiteral("internet-web-browser"), QStringLiteral(":/icons/external.svg")));
    m_editNoteAction->setIcon(QIcon::fromTheme(QStringLiteral("document-edit")));
    m_removeButton->setIcon(
        QIcon::fromTheme(QStringLiteral("edit-delete"), style()->standardIcon(QStyle::SP_TrashIcon)));
}

void FavoritesWidget::updatePaletteStyles() {
    if (m_updatingPalette) {
        return;
    }
    m_updatingPalette = true;
    applyMutedPalette(m_countLabel);
    applyMutedPalette(m_emptyTitleLabel);
    m_updatingPalette = false;
}

void FavoritesWidget::editSelectedNote() {
    const auto item = selectedFavorite();
    if (!item.has_value()) {
        return;
    }

    bool ok = false;
    const QString newNote =
        QInputDialog::getText(this, tr("Edit Favorite Note"), tr("Note for \"%1\":").arg(item->title),
                              QLineEdit::Normal, item->favoriteNote, &ok);
    if (!ok) {
        return;
    }

    if (auto res = m_repo.updateFavoriteNote(item->id, newNote); !res.has_value()) {
        QMessageBox::warning(this, tr("Favorites"), tr("Failed to update note: %1").arg(res.error()));
        return;
    }

    refresh();
}

void FavoritesWidget::removeSelectedFavorite() {
    const auto item = selectedFavorite();
    if (!item.has_value()) {
        return;
    }

    if (auto res = m_repo.removeFavorite(item->id); !res.has_value()) {
        QMessageBox::warning(this, tr("Favorites"), tr("Failed to remove favorite: %1").arg(res.error()));
        return;
    }

    const QString removedId = item->id;
    refresh();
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

    QMenu menu(this);

    QAction* copyMagnetAction = menu.addAction(m_copyMagnetButton->icon(), tr("Copy Magnet"));
    copyMagnetAction->setEnabled(hasMagnetOrHash(*item));
    connect(copyMagnetAction, &QAction::triggered, this,
            [this, selected = *item]() { emit copyMagnetRequested(selected); });

    QAction* openClientAction = menu.addAction(m_openClientButton->icon(), tr("Open Client"));
    openClientAction->setEnabled(hasMagnetOrHash(*item));
    connect(openClientAction, &QAction::triggered, this,
            [this, selected = *item]() { emit openClientRequested(selected); });

    QAction* downloadTorrentAction = menu.addAction(m_downloadTorrentAction->icon(), tr("Download .torrent"));
    downloadTorrentAction->setEnabled(!item->torrentDownloadUrl.trimmed().isEmpty());
    connect(downloadTorrentAction, &QAction::triggered, this,
            [this, selected = *item]() { emit downloadTorrentRequested(selected); });

    QAction* openDetailAction = menu.addAction(m_openDetailAction->icon(), tr("Open Webpage"));
    openDetailAction->setEnabled(!item->detailUrl.trimmed().isEmpty());
    connect(openDetailAction, &QAction::triggered, this,
            [this, selected = *item]() { emit openDetailUrlRequested(selected); });

    menu.addSeparator();

    QAction* editNoteAction = menu.addAction(m_editNoteAction->icon(), tr("Edit Note"));
    connect(editNoteAction, &QAction::triggered, this, &FavoritesWidget::editSelectedNote);

    QAction* removeAction = menu.addAction(m_removeButton->icon(), tr("Remove"));
    connect(removeAction, &QAction::triggered, this, &FavoritesWidget::removeSelectedFavorite);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

} // namespace btsearcher

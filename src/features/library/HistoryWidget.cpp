// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/library/HistoryWidget.h"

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
#include <QLabel>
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

enum HistoryColumn { ColQuery = 0, ColCategory, ColMetadataId, ColResults, ColTime, ColCount };

constexpr int kEntryIdRole = Qt::UserRole;
constexpr int kSortKeyRole = Qt::UserRole + 1;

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

} // namespace

HistoryWidget::HistoryWidget(LibraryRepository& repo, QWidget* parent) : QWidget(parent), m_repo(repo) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(6);

    auto* toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(4);

    m_searchAgainButton = new QToolButton(this);
    m_searchAgainButton->setAutoRaise(true);
    m_searchAgainButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_removeButton = new QToolButton(this);
    m_removeButton->setAutoRaise(true);
    m_removeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_clearAllButton = new QToolButton(this);
    m_clearAllButton->setAutoRaise(true);
    m_clearAllButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_countLabel = new QLabel(this);

    toolbarLayout->addWidget(m_searchAgainButton);
    toolbarLayout->addWidget(m_removeButton);
    toolbarLayout->addWidget(m_clearAllButton);
    toolbarLayout->addStretch(1);
    toolbarLayout->addWidget(m_countLabel);
    rootLayout->addLayout(toolbarLayout);

    auto* tableCard = new RoundedCardFrame(this);
    m_contentStack = new QStackedWidget(tableCard);
    tableCard->setContentWidget(m_contentStack);

    m_table = new QTableWidget(0, ColCount, m_contentStack);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setAccessibleName(tr("Search history list"));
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
    m_table->horizontalHeader()->setMinimumSectionSize(56);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(ColQuery, QHeaderView::Stretch);
    m_table->setColumnWidth(ColCategory, 110);
    m_table->setColumnWidth(ColMetadataId, 110);
    m_table->setColumnWidth(ColResults, 76);
    m_table->setColumnWidth(ColTime, 148);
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

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &HistoryWidget::updateActionStates);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*column*/) {
        if (row >= 0) {
            m_table->selectRow(row);
            triggerSearchForSelected();
        }
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &HistoryWidget::showContextMenu);

    connect(m_searchAgainButton, &QToolButton::clicked, this, &HistoryWidget::triggerSearchForSelected);
    connect(m_removeButton, &QToolButton::clicked, this, &HistoryWidget::removeSelectedEntry);
    connect(m_clearAllButton, &QToolButton::clicked, this, &HistoryWidget::clearAllHistory);

    auto* returnShortcut = new QShortcut(QKeySequence(Qt::Key_Return), m_table);
    returnShortcut->setContext(Qt::WidgetShortcut);
    connect(returnShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* enterShortcut = new QShortcut(QKeySequence(Qt::Key_Enter), m_table);
    enterShortcut->setContext(Qt::WidgetShortcut);
    connect(enterShortcut, &QShortcut::activated, this, &HistoryWidget::triggerSearchForSelected);
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, m_table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &HistoryWidget::removeSelectedEntry);

    updateIcons();
    updatePaletteStyles();
    retranslateUi();
    refresh();
}

void HistoryWidget::refresh() {
    m_entries = m_repo.listHistory();
    m_entriesById.clear();
    m_entriesById.reserve(m_entries.size());
    for (const SearchHistoryEntry& entry : m_entries) {
        m_entriesById.insert(entry.id, entry);
    }

    const bool sortingWasEnabled = m_table->isSortingEnabled();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(0);
    m_table->setRowCount(static_cast<int>(m_entries.size()));

    for (int row = 0; row < m_entries.size(); ++row) {
        const SearchHistoryEntry& entry = m_entries.at(row);

        auto* queryItem = new QTableWidgetItem(entry.rawQuery);
        queryItem->setData(kEntryIdRole, entry.id);
        queryItem->setToolTip(entry.rawQuery);

        auto* categoryItem = new QTableWidgetItem(categoryDisplayName(entry.category));
        auto* metadataItem = new QTableWidgetItem(entry.metadataId);

        auto* resultsItem = new Int64SortItem(QString::number(entry.resultCount), entry.resultCount);
        resultsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        const QString timeText = entry.searchedAt.isValid()
                                     ? entry.searchedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                     : QStringLiteral("-");
        const qint64 timeKey = entry.searchedAt.isValid() ? entry.searchedAt.toMSecsSinceEpoch() : 0;
        auto* timeItem = new Int64SortItem(timeText, timeKey);

        m_table->setItem(row, ColQuery, queryItem);
        m_table->setItem(row, ColCategory, categoryItem);
        m_table->setItem(row, ColMetadataId, metadataItem);
        m_table->setItem(row, ColResults, resultsItem);
        m_table->setItem(row, ColTime, timeItem);
    }

    m_table->setSortingEnabled(sortingWasEnabled);
    updateCountAndEmptyState();
    updateActionStates();
}

void HistoryWidget::retranslateUi() {
    m_searchAgainButton->setText(tr("Search Again"));
    m_removeButton->setText(tr("Remove"));
    m_clearAllButton->setText(tr("Clear All"));
    m_emptyTitleLabel->setText(tr("No search history"));

    m_table->setHorizontalHeaderLabels({tr("Query"), tr("Category"), tr("Metadata ID"), tr("Results"), tr("Time")});

    // Update localized category display names in existing rows.
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
        QTableWidgetItem* categoryItem = m_table->item(row, ColCategory);
        if (queryItem == nullptr || categoryItem == nullptr) {
            continue;
        }
        const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
        const auto it = m_entriesById.constFind(id);
        if (it != m_entriesById.constEnd()) {
            categoryItem->setText(categoryDisplayName(it.value().category));
        }
    }

    updateCountAndEmptyState();
}

void HistoryWidget::changeEvent(QEvent* event) {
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

std::optional<SearchHistoryEntry> HistoryWidget::selectedEntry() const {
    const int row = m_table->currentRow();
    if (row < 0) {
        return std::nullopt;
    }
    const QTableWidgetItem* queryItem = m_table->item(row, ColQuery);
    if (queryItem == nullptr) {
        return std::nullopt;
    }
    const qint64 id = queryItem->data(kEntryIdRole).toLongLong();
    const auto it = m_entriesById.constFind(id);
    if (it == m_entriesById.constEnd()) {
        return std::nullopt;
    }
    return it.value();
}

void HistoryWidget::updateActionStates() {
    const bool hasSelection = selectedEntry().has_value();
    m_searchAgainButton->setEnabled(hasSelection);
    m_removeButton->setEnabled(hasSelection);
    m_clearAllButton->setEnabled(m_table->rowCount() > 0);
}

void HistoryWidget::updateCountAndEmptyState() {
    const int count = m_table->rowCount();
    m_countLabel->setVisible(count > 0);
    m_countLabel->setText(tr("%n history item(s)", "", count));
    m_contentStack->setCurrentWidget(count > 0 ? static_cast<QWidget*>(m_table) : m_emptyPage);
}

void HistoryWidget::updateIcons() {
    m_searchAgainButton->setIcon(
        QIcon::fromTheme(QStringLiteral("system-search"), QIcon(QStringLiteral(":/icons/search.svg"))));
    m_removeButton->setIcon(
        QIcon::fromTheme(QStringLiteral("edit-delete"), style()->standardIcon(QStyle::SP_TrashIcon)));
    m_clearAllButton->setIcon(QIcon::fromTheme(
        QStringLiteral("edit-clear-history"),
        QIcon::fromTheme(QStringLiteral("edit-clear"), style()->standardIcon(QStyle::SP_DialogDiscardButton))));
}

void HistoryWidget::updatePaletteStyles() {
    if (m_updatingPalette) {
        return;
    }
    m_updatingPalette = true;
    applyMutedPalette(m_countLabel);
    applyMutedPalette(m_emptyTitleLabel);
    m_updatingPalette = false;
}

void HistoryWidget::triggerSearchForSelected() {
    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }
    emit searchRequested(entry->rawQuery, entry->category);
}

void HistoryWidget::removeSelectedEntry() {
    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }

    if (auto res = m_repo.removeHistory(entry->id); !res.has_value()) {
        QMessageBox::warning(this, tr("Search History"), tr("Failed to remove history entry: %1").arg(res.error()));
        return;
    }

    refresh();
}

void HistoryWidget::clearAllHistory() {
    if (m_table->rowCount() == 0) {
        return;
    }

    const auto reply = QMessageBox::question(this, tr("Clear Search History"),
                                             tr("Are you sure you want to clear all search history?"),
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    if (auto res = m_repo.clearHistory(); !res.has_value()) {
        QMessageBox::warning(this, tr("Search History"), tr("Failed to clear search history: %1").arg(res.error()));
        return;
    }

    refresh();
}

void HistoryWidget::showContextMenu(const QPoint& pos) {
    const QTableWidgetItem* clickedItem = m_table->itemAt(pos);
    if (clickedItem != nullptr) {
        m_table->selectRow(clickedItem->row());
    }

    const auto entry = selectedEntry();
    if (!entry.has_value()) {
        return;
    }

    QMenu menu(this);
    QAction* searchAgainAction = menu.addAction(m_searchAgainButton->icon(), tr("Search Again"));
    connect(searchAgainAction, &QAction::triggered, this, &HistoryWidget::triggerSearchForSelected);

    QAction* removeAction = menu.addAction(m_removeButton->icon(), tr("Remove"));
    connect(removeAction, &QAction::triggered, this, &HistoryWidget::removeSelectedEntry);

    menu.addSeparator();

    QAction* clearAllAction = menu.addAction(m_clearAllButton->icon(), tr("Clear All"));
    clearAllAction->setEnabled(m_table->rowCount() > 0);
    connect(clearAllAction, &QAction::triggered, this, &HistoryWidget::clearAllHistory);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

} // namespace btsearcher

// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/library/LibraryRepository.h"
#include "shared/domain/Category.h"

#include <QHash>
#include <QList>
#include <QPoint>
#include <QString>
#include <QWidget>

#include <optional>

class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QToolButton;

namespace btsearcher {

class HistoryWidget : public QWidget {
    Q_OBJECT

public:
    explicit HistoryWidget(LibraryRepository& repo, QWidget* parent = nullptr);

    void refresh();
    void focusFilterInput();
    void retranslateUi();

signals:
    void searchRequested(const QString& rawQuery, btsearcher::Category category);

protected:
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] std::optional<SearchHistoryEntry> selectedEntry() const;
    void applyFilter();
    void updateActionStates();
    void updateCountAndEmptyState();
    void updateIcons();
    void updatePaletteStyles();
    void triggerSearchForSelected();
    void removeSelectedEntry();
    void clearAllHistory();
    void showContextMenu(const QPoint& pos);
    void openFocusedContextMenu();

    LibraryRepository& m_repo;
    QList<SearchHistoryEntry> m_entries;
    QHash<qint64, SearchHistoryEntry> m_entriesById;
    bool m_updatingPalette = false;

    QLineEdit* m_filterEdit = nullptr;
    QToolButton* m_searchAgainButton = nullptr;
    QToolButton* m_removeButton = nullptr;
    QToolButton* m_clearAllButton = nullptr;
    QLabel* m_countLabel = nullptr;
    QStackedWidget* m_contentStack = nullptr;
    QTableWidget* m_table = nullptr;
    QWidget* m_emptyPage = nullptr;
    QLabel* m_emptyIconLabel = nullptr;
    QLabel* m_emptyTitleLabel = nullptr;
    QLabel* m_emptyHintLabel = nullptr;
    QPushButton* m_emptyResetFilterButton = nullptr;
};

} // namespace btsearcher

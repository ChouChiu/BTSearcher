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
class QPushButton;
class QTableWidget;

namespace btsearcher {

class HistoryWidget : public QWidget {
    Q_OBJECT

public:
    explicit HistoryWidget(LibraryRepository& repo, QWidget* parent = nullptr);

    void refresh();
    void retranslateUi();

signals:
    void searchRequested(const QString& rawQuery, btsearcher::Category category);

protected:
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] std::optional<SearchHistoryEntry> selectedEntry() const;
    void updateActionStates();
    void updateCountLabel();
    void updateIcons();
    void triggerSearchForSelected();
    void removeSelectedEntry();
    void clearAllHistory();
    void showContextMenu(const QPoint& pos);

    LibraryRepository& m_repo;
    QList<SearchHistoryEntry> m_entries;
    QHash<qint64, SearchHistoryEntry> m_entriesById;

    QPushButton* m_searchAgainButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QPushButton* m_clearAllButton = nullptr;
    QLabel* m_countLabel = nullptr;
    QTableWidget* m_table = nullptr;
};

} // namespace btsearcher

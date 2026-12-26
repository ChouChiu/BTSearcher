// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/library/LibraryRepository.h"
#include "shared/domain/TorrentResult.h"

#include <QHash>
#include <QList>
#include <QPoint>
#include <QString>
#include <QWidget>

#include <optional>

class QAction;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace btsearcher {

class FavoritesWidget : public QWidget {
    Q_OBJECT

public:
    explicit FavoritesWidget(LibraryRepository& repo, QWidget* parent = nullptr);

    void refresh();
    void retranslateUi();

signals:
    void copyMagnetRequested(const btsearcher::TorrentResult& item);
    void openClientRequested(const btsearcher::TorrentResult& item);
    void downloadTorrentRequested(const btsearcher::TorrentResult& item);
    void openDetailUrlRequested(const btsearcher::TorrentResult& item);
    void favoriteRemoved(const QString& resultId);

protected:
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] std::optional<TorrentResult> selectedFavorite() const;
    void applyFilter();
    void updateActionStates();
    void updateCountLabel();
    void updateIcons();
    void editSelectedNote();
    void removeSelectedFavorite();
    void showContextMenu(const QPoint& pos);

    LibraryRepository& m_repo;
    QList<TorrentResult> m_allFavorites;
    QHash<QString, TorrentResult> m_favoritesById;

    QLineEdit* m_filterEdit = nullptr;
    QAction* m_filterIconAction = nullptr;
    QPushButton* m_copyMagnetButton = nullptr;
    QPushButton* m_openClientButton = nullptr;
    QPushButton* m_downloadTorrentButton = nullptr;
    QPushButton* m_openDetailButton = nullptr;
    QPushButton* m_editNoteButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_countLabel = nullptr;
};

} // namespace btsearcher
